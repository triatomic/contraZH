using System;
using System.Collections.Generic;
using System.Text.RegularExpressions;
using System.IO;
using System.Linq;
using System.Runtime.InteropServices;
using System.Security.Cryptography;
using System.Text;
using System.Threading;
using System.Web.Script.Serialization;
using Microsoft.Win32.SafeHandles;

namespace ContraReleasePreparation
{
    public static class Json
    {
        public static T Read<T>(string path) { return new JavaScriptSerializer { MaxJsonLength = 16777216 }.Deserialize<T>(File.ReadAllText(path)); }
        public static void Write(string path, object value)
        {
            byte[] bytes = new UTF8Encoding(false).GetBytes(new JavaScriptSerializer { MaxJsonLength = 16777216 }.Serialize(value));
            using (var f = new FileStream(path, FileMode.CreateNew, FileAccess.Write, FileShare.None)) { f.Write(bytes, 0, bytes.Length); f.Flush(true); }
        }
    }

    public static class Paths
    {
        public static string Asset(string path)
        {
            string value = path.Replace('/', '\\');
            if (value.Length == 0 || value.Length > 259 || value[0] == '\\' || value.Any(c => c < 32 || c > 126)) throw new IOException("Invalid name inside the BIG archive: " + path);
            foreach (string part in value.Split('\\'))
                if (part.Length == 0 || part == "." || part == ".." || Regex.IsMatch(part, @"^(CON|PRN|AUX|NUL|COM[1-9]|LPT[1-9])(?:\.|$)", RegexOptions.IgnoreCase) || part.IndexOfAny(Path.GetInvalidFileNameChars()) >= 0 || part.EndsWith(".") || part.EndsWith(" "))
                    throw new IOException("Invalid path inside the BIG archive: " + path);
            return value;
        }
        public static void PlainDirectory(string path)
        {
            for (var dir = new DirectoryInfo(Path.GetFullPath(path)); dir != null; dir = dir.Parent)
                if (dir.Exists && (dir.Attributes & FileAttributes.ReparsePoint) != 0) throw new IOException("The destination folder must not be a symbolic link or junction: " + dir.FullName);
        }
        public static void PlainFile(string path)
        {
            if (File.Exists(path) && (File.GetAttributes(path) & FileAttributes.ReparsePoint) != 0) throw new IOException("The destination file is a symbolic link: " + path);
        }
        public static void SafeCloudPath(string path)
        {
            var attrs = File.GetAttributes(path);
            if ((attrs & FileAttributes.ReparsePoint) == 0) return;
            using (var h = CreateFile(path, 0, 7, IntPtr.Zero, 3, 0x02200000, IntPtr.Zero))
            {
                if (h.IsInvalid) throw new IOException("Could not verify the Dropbox file placeholder: " + path);
                byte[] data = new byte[16384]; int returned;
                if (!DeviceIoControl(h, 0x900A8, IntPtr.Zero, 0, data, data.Length, out returned, IntPtr.Zero)) throw new IOException("Could not read the file link type: " + path);
                uint tag = BitConverter.ToUInt32(data, 0);
                if ((tag & 0xFFFF0FFFu) != 0x9000001Au) throw new IOException("Symbolic links and junctions are not allowed in the source: " + path);
            }
        }
        [DllImport("kernel32.dll", CharSet = CharSet.Unicode, SetLastError = true)] static extern SafeFileHandle CreateFile(string name, uint access, uint share, IntPtr security, uint creation, uint flags, IntPtr template);
        [DllImport("kernel32.dll", SetLastError = true)] static extern bool DeviceIoControl(SafeFileHandle h, uint code, IntPtr input, int inputSize, byte[] output, int outputSize, out int returned, IntPtr overlapped);
    }

    public sealed class AssetFile
    {
        public string Name, FullPath, Hash;
        public long Size, Ticks;
    }
    internal static class Snapshot
    {
        public static void AssertFile(AssetFile f) { var i = new FileInfo(f.FullPath); if (!i.Exists || i.Length != f.Size || i.LastWriteTimeUtc.Ticks != f.Ticks) throw new IOException("A file changed while the archive was being built: " + f.Name); }
    }
    public static class Hashing
    {
        public static string Bytes(byte[] bytes) { using (var h = SHA256.Create()) return Hex(h.ComputeHash(bytes)); }
        public static string File(string path, CancellationToken token) { using (var f = new FileStream(path, FileMode.Open, FileAccess.Read, FileShare.Read)) return Stream(f, f.Length, token); }
        public static string Stream(Stream stream, long count, CancellationToken token)
        {
            using (var h = SHA256.Create()) { Copy(stream, null, count, h, token); return Hex(h.Hash); }
        }
        public static string Copy(Stream input, Stream output, long count, HashAlgorithm hash, CancellationToken cancel)
        {
            byte[] buffer = new byte[1048576];
            while (count > 0) { cancel.ThrowIfCancellationRequested(); int n = input.Read(buffer, 0, (int)Math.Min(buffer.Length, count)); if (n == 0) throw new EndOfStreamException("Unexpected end of file."); if (output != null) output.Write(buffer, 0, n); hash.TransformBlock(buffer, 0, n, buffer, 0); count -= n; }
            hash.TransformFinalBlock(new byte[0], 0, 0); return Hex(hash.Hash);
        }
        static string Hex(byte[] bytes) { return BitConverter.ToString(bytes).Replace("-", "").ToLowerInvariant(); }
    }

    public sealed class BigEntry { public string Name, Hash; public uint Offset, Size; }
    public sealed class BigArchive
    {
        public string PathName;
        public List<BigEntry> Entries = new List<BigEntry>();
        public static BigArchive Read(string path)
        {
            var result = new BigArchive { PathName = path };
            using (var f = new FileStream(path, FileMode.Open, FileAccess.Read, FileShare.Read))
            using (var r = new BinaryReader(f, Encoding.ASCII))
            {
                if (f.Length < 16 || f.Length > uint.MaxValue) throw new IOException("The BIG archive size is invalid.");
                string magic = Encoding.ASCII.GetString(r.ReadBytes(4));
                if (magic != "BIGF" && magic != "BIG4") throw new IOException("The file is not a BIGF or BIG4 archive.");
                uint size = r.ReadUInt32(), count = BE(r), end = BE(r);
                if (size != f.Length || count > 100000 || end < 16 || end > f.Length) throw new IOException("The BIG archive header is damaged.");
                var names = new HashSet<string>(StringComparer.OrdinalIgnoreCase);
                for (uint i = 0; i < count; i++)
                {
                    if (f.Position + 9 > end) throw new IOException("The BIG archive index is damaged.");
                    uint offset = BE(r), length = BE(r); var bytes = new List<byte>(); bool terminated = false;
                    while (f.Position < end && bytes.Count <= 259) { byte b = r.ReadByte(); if (b == 0) { terminated = true; break; } if (b > 126 || b < 32) throw new IOException("The BIG archive contains an invalid name."); bytes.Add(b); }
                    if (!terminated) throw new IOException("The BIG archive contains an incomplete name.");
                    string name = Paths.Asset(Encoding.ASCII.GetString(bytes.ToArray()));
                    if (!names.Add(name) || offset < end || (long)offset + length > f.Length) throw new IOException("Overlapping or duplicate BIG entry: " + name);
                    result.Entries.Add(new BigEntry { Name = name, Offset = offset, Size = length });
                }
                long previousEnd = end;
                foreach (var e in result.Entries.OrderBy(e => e.Offset)) { if (e.Offset < previousEnd) throw new IOException("The BIG archive contains overlapping data."); previousEnd = (long)e.Offset + e.Size; }
            }
            return result;
        }
        static uint BE(BinaryReader r) { byte[] b = r.ReadBytes(4); if (b.Length != 4) throw new EndOfStreamException(); return (uint)(b[0] << 24 | b[1] << 16 | b[2] << 8 | b[3]); }
    }
    public sealed class ChannelFile { public string Path, Hash; public long Size; }
    public sealed class MerserRelease
    {
        public int Format = 1;
        public bool FollowDev;
        public string Channel = "Merser", Version;
        public List<ChannelFile> Files = new List<ChannelFile>();
    }
    public static class ChannelRelease
    {
        public const string Manifest = @"__ContraUpdater\merser-release.json";
        internal static MerserRelease ReadRelease(string source, string channel)
        {
            string path = Path.Combine(source, Manifest);
            if (!File.Exists(path)) path = Path.Combine(source, @"__ContraUpdater\mercer-release.json");
            if (channel == "Dev") {
                if (File.Exists(path)) throw new LocalUpdateException("This is a Merser folder. Select the Dev !010 folder for Dev.");
                return null;
            }
            if (channel != "Merser") throw new LocalUpdateException("Unknown version.");
            if (!File.Exists(path)) throw new LocalUpdateException("Release list missing. Select the Merser folder containing __ContraUpdater.");
            Paths.SafeCloudPath(path);
            MerserRelease release;
            try { release = Json.Read<MerserRelease>(path); }
            catch (Exception ex) {
                if (!(ex is IOException || ex is ArgumentException || ex is InvalidOperationException)) { throw; }
                throw new LocalUpdateException("Cannot read __ContraUpdater/merser-release.json. Re-sync this file or ask the publisher to repair it.");
            }
            if (release == null || release.Format != 1 || (release.Channel != "Merser" && release.Channel != "Mercer") || release.Files == null)
                throw new LocalUpdateException("Invalid Merser release list. Ask the publisher to repair __ContraUpdater/merser-release.json.");
            var names = new HashSet<string>(StringComparer.OrdinalIgnoreCase);
            foreach (var item in release.Files) {
                if (item == null || item.Size < 0 || item.Hash == null || item.Hash.Length != 64 || item.Hash.Any(c => !Uri.IsHexDigit(c)))
                    throw new LocalUpdateException("Invalid file entry in the Merser release list.");
                item.Path = Paths.Asset(item.Path);
                if (!names.Add(item.Path)) throw new LocalUpdateException("The Merser release contains duplicate files: " + item.Path);
            }
            return release;
        }
        // Only the versioned online package may advance independently of a sealed release.
        public static List<AssetFile> SelectFiles(string source, string channel, List<AssetFile> files)
        {
            return SelectFiles(source, channel, files, null);
        }

        internal static List<AssetFile> SelectFiles(string source, string channel, List<AssetFile> files, AssetFile devPackage)
        {
            var release = ReadRelease(source, channel);
            var latest = OnlinePackage.Latest(files);
            if (devPackage != null && (latest == null || OnlinePackage.Supersedes(devPackage, latest.Name))) latest = devPackage;
            var selected = files.Where(f => OnlinePackage.VersionOf(f.Name) == null).ToList();
            if (release != null) {
                var names = new HashSet<string>(release.Files.Select(f => f.Path), StringComparer.OrdinalIgnoreCase);
                selected.RemoveAll(f => !names.Contains(f.Name));
                var available = new HashSet<string>(selected.Select(f => f.Name), StringComparer.OrdinalIgnoreCase);
                if (latest != null) available.Add(latest.Name);
                foreach (var item in release.Files) {
                    if (!available.Contains(item.Path) && !OnlinePackage.Supersedes(latest, item.Path))
                        throw new LocalUpdateException("Missing release file: " + item.Path + ". Check Dropbox selective sync and make the Merser folder available offline.");
                }
            }
            if (latest != null) selected.Add(latest);
            return selected.OrderBy(f => f.Name, StringComparer.OrdinalIgnoreCase).ToList();
        }
        public static void Verify(string source, string channel, List<AssetFile> files, CancellationToken token)
        {
            var release = ReadRelease(source, channel);
            if (release == null) return;
            var actual = files.ToDictionary(f => f.Name, StringComparer.OrdinalIgnoreCase);
            var latest = OnlinePackage.Latest(files);
            foreach (var item in release.Files) {
                token.ThrowIfCancellationRequested();
                if (OnlinePackage.Supersedes(latest, item.Path)) continue;
                AssetFile file;
                if (!actual.TryGetValue(item.Path, out file))
                    throw new LocalUpdateException("Missing release file: " + item.Path + ". Make the whole Merser folder available offline.");
                if (file.Size != item.Size || !string.Equals(file.Hash, item.Hash, StringComparison.OrdinalIgnoreCase))
                    throw new LocalUpdateException("File differs from release " + release.Version + ": " + item.Path + ". If Dropbox is up to date, ask the publisher to verify this file and its release list.");
            }
            string content = release.Files.Any(f => f.Path.Equals(@"Merser\SmartAttack.big", StringComparison.OrdinalIgnoreCase)) ? "Merser" : "Mercer";
            foreach (string required in new[] { "generalszh.exe", content + @"\SmartAttack.big", content + @"\Data\Cursors\SCCForceAttackLocal29.ani" })
                if (!release.Files.Any(f => f.Path.Equals(required, StringComparison.OrdinalIgnoreCase)))
                    throw new LocalUpdateException("The Merser release is missing a required game file: " + required);
        }
    }
    public sealed class TreeSnapshot
    {
        public const string PublisherDirectory = "__ContraUpdater";
        public static bool ControlPath(string path) { return path.Replace('/', '\\').Split('\\')[0].Equals(PublisherDirectory, StringComparison.OrdinalIgnoreCase); }
        public string Root, Fingerprint;
        public List<AssetFile> Files;
        public long Bytes { get { return Files.Sum(f => f.Size); } }
        public static bool Ignored(string name) { return new[] { "desktop.ini", "thumbs.db", ".ds_store" }.Contains(name, StringComparer.OrdinalIgnoreCase); }
        public static List<AssetFile> Inventory(string root)
        {
            var result = new List<AssetFile>(); Walk(root, root, result);
            result.Sort((a, b) => StringComparer.OrdinalIgnoreCase.Compare(a.Name, b.Name));
            if (result.Count > 100000 || result.Select(f => f.Name).Distinct(StringComparer.OrdinalIgnoreCase).Count() != result.Count) throw new IOException("The source file count is invalid, or the source contains duplicate paths.");
            return result;
        }
        static void Walk(string root, string directory, List<AssetFile> output)
        {
            Paths.SafeCloudPath(directory);
            foreach (var p in Directory.GetFiles(directory))
            {
                if (Ignored(Path.GetFileName(p))) continue;
                Paths.SafeCloudPath(p); var f = new FileInfo(p);
                string name = Paths.Asset(p.Substring(root.Length + 1));
                if (name.Split('\\')[0].Equals(".ContraDevSync", StringComparison.OrdinalIgnoreCase)) throw new IOException("The source contains the reserved updater folder.");
                output.Add(new AssetFile { Name = name, FullPath = p, Size = f.Length, Ticks = f.LastWriteTimeUtc.Ticks });
            }
            foreach (var dir in Directory.GetDirectories(directory)) {
                if (directory == root && ControlPath(Path.GetFileName(dir))) continue;
                Walk(root, dir, output);
            }
        }
    }
    internal static class OnlinePackage
    {
        const string Prefix = "genonline_zerohour@";
        const string Extension = ".gpk";

        internal static Version VersionOf(string name)
        {
            if (!name.StartsWith(Prefix, StringComparison.OrdinalIgnoreCase) ||
                !name.EndsWith(Extension, StringComparison.OrdinalIgnoreCase)) return null;
            string number = name.Substring(Prefix.Length, name.Length - Prefix.Length - Extension.Length);
            Version version;
            if (!Version.TryParse(number, out version) || version.Build < 0 ||
                number.Any(c => c != '.' && (c < '0' || c > '9'))) return null;
            return version;
        }

        internal static AssetFile Latest(IEnumerable<AssetFile> files)
        {
            return files.Select(f => new { File = f, Version = VersionOf(f.Name) })
                .Where(x => x.Version != null).OrderByDescending(x => x.Version)
                .ThenBy(x => x.File.Name, StringComparer.OrdinalIgnoreCase)
                .Select(x => x.File).FirstOrDefault();
        }

        internal static bool Supersedes(AssetFile latest, string listed)
        {
            var version = VersionOf(listed);
            return latest != null && version != null && VersionOf(latest.Name) > version;
        }

    }
    internal static class FileTransaction
    {
        public static string Target(string game, string relative)
        {
            relative = Paths.Asset(relative); string full = Path.GetFullPath(Path.Combine(game, relative));
            if (!full.StartsWith(Path.GetFullPath(game).TrimEnd('\\') + "\\", StringComparison.OrdinalIgnoreCase)) throw new IOException("The path points outside the game folder.");
            Paths.PlainDirectory(Path.GetDirectoryName(full)); Paths.PlainFile(full); return full;
        }
    }
    public sealed class LocalUpdateException : IOException { public LocalUpdateException(string message) : base(message) { } }
    public sealed class DevHunk { public string Before, After; }
    public sealed class DevTextPatch { public string Path, BaseHash; public List<DevHunk> Hunks; }
    public sealed class DevArchivePatch { public string Path, BaseArchive; public List<DevTextPatch> Patches; public List<string> ExtraEntries; }
    public sealed class DevOverlayPolicy
    {
        public int Format = 1;
        public string DevEngineHash;
        public List<string> Overrides;
        public List<DevArchivePatch> Archives;
    }

    public static class MerserBaseSync
    {
        public const string PolicyPath = @"Merser\DevOverlay.json";
        static readonly Encoding Bytes = Encoding.GetEncoding(28591);

        static TreeSnapshot CaptureSource(string root, string channel)
        {
            var files = ChannelRelease.SelectFiles(root, channel, TreeSnapshot.Inventory(root));
            foreach (var file in files)
            {
                try
                {
                    file.Hash = Hashing.File(file.FullPath, CancellationToken.None);
                }
                catch (IOException ex)
                {
                    throw new IOException("Unable to read " + file.FullPath + ": " + ex.Message, ex);
                }
                Snapshot.AssertFile(file);
            }
            ChannelRelease.Verify(root, channel, files, CancellationToken.None);
            string canonical = string.Join("\n", files.Select(f => f.Name + "\t" + f.Size + "\t" + f.Hash));
            return new TreeSnapshot { Root = root, Files = files, Fingerprint = Hashing.Bytes(Encoding.UTF8.GetBytes(canonical)) };
        }

        static string SourceDirectory(string path)
        {
            var root = new DirectoryInfo(Path.GetFullPath(path));
            for (var dir = root; dir != null; dir = dir.Parent)
            {
                Paths.SafeCloudPath(dir.FullName);
            }
            return root.FullName.TrimEnd('\\');
        }

        static bool Overlaps(string a, string b)
        {
            return (a + "\\").StartsWith(b + "\\", StringComparison.OrdinalIgnoreCase) ||
                (b + "\\").StartsWith(a + "\\", StringComparison.OrdinalIgnoreCase);
        }

        static bool Cached(string directory, string key)
        {
            try
            {
                Paths.PlainDirectory(directory);
                var seal = FileTransaction.Target(directory, ChannelRelease.Manifest);
                if (!File.Exists(seal) || Json.Read<MerserRelease>(seal).Version != key)
                {
                    return false;
                }
                var declared = ChannelRelease.ReadRelease(directory, "Merser");
                var inventory = TreeSnapshot.Inventory(directory);
                if (declared.Files.Count != inventory.Count)
                {
                    return false;
                }
                var snapshot = CaptureSource(directory, "Merser");
                return snapshot.Files.Count == inventory.Count;
            }
            catch (Exception ex)
            {
                if (!(ex is IOException || ex is ArgumentException || ex is InvalidOperationException)) { throw; }
                return false;
            }
        }

        public static string Prepare(string devPath, string merserPath, string cachePath)
        {
            string dev = SourceDirectory(devPath), merser = SourceDirectory(merserPath);
            string cache = Path.GetFullPath(cachePath).TrimEnd('\\');
            if (Overlaps(dev, merser) || Overlaps(dev, cache) || Overlaps(merser, cache))
            {
                throw new IOException("Dev, Merser and cache directories must be separate.");
            }
            Paths.PlainDirectory(cache);
            Directory.CreateDirectory(cache);
            string lockFile = FileTransaction.Target(cache, "prepare.lock");
            using (var held = new FileStream(lockFile, FileMode.OpenOrCreate, FileAccess.ReadWrite, FileShare.None))
            {
                string policyPath = Path.Combine(merser, PolicyPath);
                Paths.SafeCloudPath(Path.GetDirectoryName(policyPath));
                Paths.SafeCloudPath(policyPath);
                var header = Json.Read<DevOverlayPolicy>(policyPath);
                string engine = Path.Combine(dev, "generalszh.exe");
                Paths.SafeCloudPath(engine);
                if (header == null || !string.Equals(header.DevEngineHash,
                    Hashing.File(engine, CancellationToken.None), StringComparison.OrdinalIgnoreCase))
                {
                    throw new IOException("The Dev engine changed. A compatible Merser build is required.");
                }
                var ds = CaptureSource(dev, "Dev");
                var ms = CaptureSource(merser, "Merser");
                string sealName = ChannelRelease.Manifest;
                if (!File.Exists(Path.Combine(merser, sealName)))
                {
                    sealName = @"__ContraUpdater\mercer-release.json";
                }
                string sealPath = Path.Combine(merser, sealName);
                string sealHash = Hashing.File(sealPath, CancellationToken.None);
                string key = Hashing.Bytes(Encoding.UTF8.GetBytes("DevOverlay-v1\n" + ds.Fingerprint + ms.Fingerprint + sealHash));
                foreach (var directory in Directory.GetDirectories(cache, key + "-*"))
                {
                    if (Cached(directory, key))
                    {
                        return directory;
                    }
                }
                string id = Guid.NewGuid().ToString("N");
                string stage = Path.Combine(cache, ".preparing-" + id);
                string result = Path.Combine(cache, key + "-" + id);
                Directory.CreateDirectory(stage);
                try
                {
                    Compose(stage, ds, ms, delegate { }, CancellationToken.None);
                    if (CaptureSource(dev, "Dev").Fingerprint != ds.Fingerprint ||
                        CaptureSource(merser, "Merser").Fingerprint != ms.Fingerprint ||
                        Hashing.File(sealPath, CancellationToken.None) != sealHash)
                    {
                        throw new IOException("An update source changed during preparation.");
                    }
                    var release = new MerserRelease { Version = key };
                    foreach (var file in TreeSnapshot.Inventory(stage))
                    {
                        release.Files.Add(new ChannelFile { Path = file.Name, Size = file.Size, Hash = Hashing.File(file.FullPath, CancellationToken.None) });
                    }
                    string seal = FileTransaction.Target(stage, ChannelRelease.Manifest);
                    Directory.CreateDirectory(Path.GetDirectoryName(seal));
                    Json.Write(seal, release);
                    if (!Cached(stage, key))
                    {
                        throw new IOException("Prepared release failed final verification.");
                    }
                    Directory.Move(stage, result);
                    return result;
                }
                finally
                {
                    if (Directory.Exists(stage))
                    {
                        Directory.Delete(stage, true);
                    }
                }
            }
        }


        static void Compose(string output, TreeSnapshot dev, TreeSnapshot merser, Action<string> progress, CancellationToken token)
        {
            var mf = merser.Files.ToDictionary(f => f.Name, StringComparer.OrdinalIgnoreCase);
            AssetFile policyFile;
            if (!mf.TryGetValue(PolicyPath, out policyFile)) throw new LocalUpdateException("Merser is missing its Dev overlay policy.");
            var policy = Json.Read<DevOverlayPolicy>(policyFile.FullPath);
            if (policy == null || policy.Format != 1 || policy.Overrides == null || policy.Archives == null) throw new LocalUpdateException("Invalid Merser Dev overlay policy.");
            var engine = dev.Files.FirstOrDefault(f => f.Name.Equals("generalszh.exe", StringComparison.OrdinalIgnoreCase));
            if (string.IsNullOrEmpty(policy.DevEngineHash) || engine == null || !engine.Hash.Equals(policy.DevEngineHash, StringComparison.OrdinalIgnoreCase))
            {
                throw new LocalUpdateException("Dev updated its game engine. A compatible Merser build is required. The installed version was kept.");
            }
            var overrides = new HashSet<string>(policy.Overrides.Select(Paths.Asset), StringComparer.OrdinalIgnoreCase);
            if (overrides.Count != policy.Overrides.Count) throw new IOException("Duplicate overlay override.");
            if (!overrides.Contains(PolicyPath)) throw new LocalUpdateException("The overlay policy must be part of the Merser release.");
            var files = dev.Files.ToDictionary(f => f.Name, StringComparer.OrdinalIgnoreCase);
            foreach (string name in overrides) {
                AssetFile file;
                if (!mf.TryGetValue(name, out file)) throw new LocalUpdateException("Merser override missing: " + name);
                files[name] = file;
            }
            progress("Combining current Dev files with Merser...");
            var online = OnlinePackage.Latest(merser.Files.Concat(dev.Files));
            if (online != null) {
                foreach (string older in files.Keys.Where(name => OnlinePackage.Supersedes(online, name)).ToList()) files.Remove(older);
                files[online.Name] = online;
            }
            foreach (var file in files.Values) {
                token.ThrowIfCancellationRequested(); Snapshot.AssertFile(file);
                string target = FileTransaction.Target(output, file.Name); Directory.CreateDirectory(Path.GetDirectoryName(target));
                File.Copy(file.FullPath, target);
                if (Hashing.File(target, token) != file.Hash) throw new LocalUpdateException("A source file changed: " + file.Name);
                Snapshot.AssertFile(file);
            }
            var patched = new HashSet<string>(StringComparer.OrdinalIgnoreCase);
            foreach (var archive in policy.Archives) {
                string path = Paths.Asset(archive.Path);
                if (!overrides.Contains(path) || !patched.Add(path) || archive.Patches == null) throw new LocalUpdateException("Invalid archive overlay: " + path);
                var ours = ReadArchive(FileTransaction.Target(output, path));
                Dictionary<string, byte[]> incoming = null;
                if (!string.IsNullOrEmpty(archive.BaseArchive)) {
                    string name = Paths.Asset(archive.BaseArchive);
                    var baseFile = dev.Files.SingleOrDefault(f => f.Name.Equals(name, StringComparison.OrdinalIgnoreCase));
                    if (baseFile == null) throw new IOException("Missing Dev archive: " + name);
                    incoming = ReadArchive(baseFile.FullPath);
                }
                var names = new HashSet<string>(StringComparer.OrdinalIgnoreCase);
                foreach (var patch in archive.Patches) {
                    string entry = Paths.Asset(patch.Path);
                    if (!ours.ContainsKey(entry) || !names.Add(entry) || patch.Hunks == null) throw new LocalUpdateException("Invalid text overlay: " + entry);
                    byte[] data = null;
                    if (incoming != null) incoming.TryGetValue(entry, out data);
                    else {
                        var asset = dev.Files.FirstOrDefault(f => f.Name.Equals(entry, StringComparison.OrdinalIgnoreCase));
                        if (asset != null) { data = File.ReadAllBytes(asset.FullPath); if (Hashing.Bytes(data) != asset.Hash) throw new LocalUpdateException("Dev changed during merge: " + entry); }
                    }
                    if (data == null) throw new LocalUpdateException("Dev removed a file used by Merser: " + entry + ". A compatible Merser update is required.");
                    if (Hashing.Bytes(data).Equals(patch.BaseHash, StringComparison.OrdinalIgnoreCase)) continue;
                    ours[entry] = ApplyPatch(entry, data, patch.Hunks);
                }
                if (incoming != null) {
                    var extra = new HashSet<string>((archive.ExtraEntries ?? new List<string>()).Select(Paths.Asset), StringComparer.OrdinalIgnoreCase);
                    foreach (var file in incoming) {
                        if (extra.Contains(file.Key) && (!ours.ContainsKey(file.Key) || Hashing.Bytes(ours[file.Key]) != Hashing.Bytes(file.Value)))
                            throw new LocalUpdateException("Dev added an archive entry used by Merser: " + file.Key + ". A compatible Merser update is required.");
                        if (!names.Contains(file.Key)) ours[file.Key] = file.Value;
                    }
                    foreach (string name in ours.Keys.ToList()) if (!names.Contains(name) && !extra.Contains(name) && !incoming.ContainsKey(name)) ours.Remove(name);
                } else {
                    foreach (var file in dev.Files) {
                        byte[] data;
                        if (!names.Contains(file.Name) && ours.TryGetValue(file.Name, out data) && Hashing.Bytes(data) != file.Hash)
                            throw new LocalUpdateException("Dev added a file already used by Merser: " + file.Name + ". A compatible Merser update is required.");
                    }
                }
                WriteArchive(FileTransaction.Target(output, path), ours, token);
            }
            ValidateCommandSets(output);
        }

        static void ValidateCommandSets(string output)
        {
            var overlay = ReadArchive(FileTransaction.Target(output, @"Merser\SmartAttack.big"));
            Func<string, byte[]> read = name => {
                name = Paths.Asset(name);
                byte[] data;
                if (overlay.TryGetValue(name, out data)) return data;
                string path = FileTransaction.Target(output, name);
                return File.Exists(path) ? File.ReadAllBytes(path) : null;
            };
            byte[] buttons = read(@"Data\INI\CommandButton.ini"), sets = read(@"Data\INI\CommandSet.ini");
            if (buttons == null || sets == null) return;
            Func<string, HashSet<string>, string> expand = null;
            expand = (name, stack) => {
                name = Paths.Asset(name);
                if (!stack.Add(name)) throw new LocalUpdateException("Circular INI include: " + name);
                byte[] data = read(name);
                if (data == null) throw new LocalUpdateException("Missing INI include: " + name);
                var result = new StringBuilder();
                foreach (string raw in Bytes.GetString(data).Split('\n')) {
                    string line = raw.Split(';')[0].Trim();
                    var include = Regex.Match(line, "^#include\\s+[\\\"<]([^\\\">]+)[\\\">]", RegexOptions.IgnoreCase);
                    if (include.Success) {
                        string child = include.Groups[1].Value.Replace('/', '\\');
                        if (!child.StartsWith(@"Data\", StringComparison.OrdinalIgnoreCase)) child = Path.Combine(Path.GetDirectoryName(name), child);
                        result.AppendLine(expand(child, stack));
                    } else result.AppendLine(line);
                }
                stack.Remove(name);
                return result.ToString();
            };
            var names = new HashSet<string>(Regex.Matches(expand(@"Data\INI\CommandButton.ini", new HashSet<string>(StringComparer.OrdinalIgnoreCase)), @"(?m)^CommandButton\s+(\S+)")
                .Cast<Match>().Select(m => m.Groups[1].Value), StringComparer.Ordinal);
            string current = null;
            foreach (string line in expand(@"Data\INI\CommandSet.ini", new HashSet<string>(StringComparer.OrdinalIgnoreCase)).Split('\n')) {
                var heading = Regex.Match(line, @"^CommandSet\s+(\S+)");
                if (heading.Success) current = heading.Groups[1].Value;
                else if (line.Trim() == "End") current = null;
                else if (current != null) {
                    var slot = Regex.Match(line, @"^\d+\s*=\s*(\S+)");
                    if (slot.Success && !slot.Groups[1].Value.Equals("None", StringComparison.OrdinalIgnoreCase) && !names.Contains(slot.Groups[1].Value))
                        throw new LocalUpdateException("Invalid update: " + current + " references missing button " + slot.Groups[1].Value + ". The installed version was kept.");
                }
            }
        }

        public static byte[] ApplyPatch(string name, byte[] data, List<DevHunk> hunks)
        {
            string text = Bytes.GetString(data), newline = text.Contains("\r\n") ? "\r\n" : "\n";
            text = text.Replace("\r\n", "\n");
            foreach (var h in hunks) {
                if (h == null || string.IsNullOrEmpty(h.Before) || h.After == null) throw new LocalUpdateException("Invalid merge rule: " + name);
                int at = text.IndexOf(h.Before, StringComparison.Ordinal);
                if (at >= 0 && text.IndexOf(h.Before, at + 1, StringComparison.Ordinal) < 0) {
                    text = text.Substring(0, at) + h.After + text.Substring(at + h.Before.Length); continue;
                }
                int done = string.IsNullOrEmpty(h.After) ? -1 : text.IndexOf(h.After, StringComparison.Ordinal);
                if (at < 0 && done >= 0 && text.IndexOf(h.After, done + 1, StringComparison.Ordinal) < 0) continue;
                throw new LocalUpdateException("Dev and Merser both changed " + name + ". The installed version was kept. A compatible Merser update is required.");
            }
            return Bytes.GetBytes(text.Replace("\n", newline));
        }

        internal static Dictionary<string, byte[]> ReadArchive(string path)
        {
            var result = new Dictionary<string, byte[]>(StringComparer.OrdinalIgnoreCase);
            var archive = BigArchive.Read(path);
            using (var stream = File.OpenRead(path)) using (var reader = new BinaryReader(stream))
                foreach (var entry in archive.Entries) { stream.Position = entry.Offset; var data = reader.ReadBytes(checked((int)entry.Size)); if (data.Length != entry.Size) throw new EndOfStreamException(); result.Add(entry.Name, data); }
            return result;
        }
        internal static void WriteArchive(string path, Dictionary<string, byte[]> entries, CancellationToken token)
        {
            var files = entries.OrderBy(e => e.Key, StringComparer.OrdinalIgnoreCase).ToList();
            long header = 16 + files.Sum(e => 9L + Encoding.ASCII.GetByteCount(e.Key)), total = header + files.Sum(e => (long)e.Value.Length);
            if (total > uint.MaxValue) throw new IOException("Archive exceeds 4 GB.");
            using (var stream = new FileStream(path, FileMode.Create, FileAccess.Write, FileShare.None)) using (var writer = new BinaryWriter(stream)) {
                Action<uint> be = n => writer.Write(new[] { (byte)(n >> 24), (byte)(n >> 16), (byte)(n >> 8), (byte)n });
                writer.Write(Encoding.ASCII.GetBytes("BIGF")); writer.Write((uint)total); be((uint)files.Count); be((uint)header);
                uint offset = (uint)header;
                foreach (var e in files) { be(offset); be((uint)e.Value.Length); writer.Write(Encoding.ASCII.GetBytes(e.Key)); writer.Write((byte)0); offset += (uint)e.Value.Length; }
                foreach (var e in files) { token.ThrowIfCancellationRequested(); writer.Write(e.Value); }
                writer.Flush(); stream.Flush(true);
            }
            BigArchive.Read(path);
        }
    }
}
