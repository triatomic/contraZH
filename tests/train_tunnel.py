"""Run with python tests/train_tunnel.py <generalszh_c.exe> <Contra game directory>."""
import json
from pathlib import Path
import shutil
import socket
import subprocess
import sys
import tempfile
import time


def run(game, port):
    def call(command, **args):
        with socket.create_connection(("127.0.0.1", port), timeout=10) as conn:
            request = {"id": 1, "cmd": command, "args": args}
            conn.sendall(json.dumps(request).encode() + b"\n")
            response = json.loads(conn.makefile("rb").readline())
        if not response["ok"]:
            raise RuntimeError(response)
        return response["result"]

    def wait_for(frame):
        deadline = time.monotonic() + 30
        while time.monotonic() < deadline:
            if game.poll() is not None:
                raise RuntimeError(f"Game exited with {game.returncode}")
            try:
                status = call("game.status")
            except ConnectionRefusedError:
                time.sleep(0.1)
                continue
            if status.get("start_error"):
                raise RuntimeError(status["start_error"])
            if status["in_game"] and status["frame"] >= frame:
                return status["frame"]
            time.sleep(0.01)
        raise TimeoutError(f"Game did not reach frame {frame}")

    def step(frames):
        frame = call("game.status")["frame"]
        call("game.step", frames=frames)
        wait_for(frame + frames)

    def objects():
        return call("objects.list")["objects"]

    def spawn(template, x, y, player="player0", angle=0):
        return call("objects.spawn", template=template, x=x, y=y, player=player, angle=angle)["ids"][0]

    def health():
        return {obj["id"]: obj["health"] for obj in objects()}

    wait_for(1)
    step(10)
    tanks = [obj["id"] for obj in objects() if obj["template"] == "Tank_ChinaTankBattleMaster"]
    call("objects.destroy", ids=tanks, how="remove")
    train = [obj for obj in objects() if "Train" in obj["template"]]
    assert len(train) == 6
    call("players.set", player="player0", upgrades=["Upgrade_ChinaThermiteShells"])
    step(150)
    wagon = max((obj for obj in objects() if obj["template"] == "GLAVehicleTrainWagonAntiTank"),
                key=lambda obj: obj["position"]["y"])["id"]
    tank = spawn("Flam_ChinaTankBattleMaster", 925, 565, angle=3.14159)
    call("orders.attack", ids=[tank], target=wagon, force=True)
    step(60)
    before = health()[wagon]
    assert before < 1500, "Thermite failed to attach before the tunnel"
    step(40)
    underground = objects()
    position = next(obj["position"] for obj in underground if obj["id"] == wagon)
    assert 680 <= position["y"] <= 1460 and position["z"] < 120, "Wagon did not enter the ridge"
    assert any(obj["template"] == "ChinaSmallTankThermiteShell" and
               abs(obj["position"]["y"] - position["y"]) < 5 for obj in underground), "Shell did not follow"
    assert health()[wagon] < before, "Attached thermite stopped burning underground"
    if tank in health():
        call("objects.destroy", ids=[tank], how="remove")
    step(50)
    for car in train:
        call("objects.set", ids=[car["id"]], health=car["max_health"])

    # The lock-on probe must fire at the surface when the nearest enemy is buried.
    probe = spawn("RadiationFieldMedium", 800, 990)
    witness = spawn("Tank_ChinaTankBattleMaster", 825, 990)
    step(15)
    assert health()[witness] < 500, "A buried wagon intercepted the ground shot"
    call("objects.destroy", ids=[probe, witness], how="remove")

    # Each field must hit its surface witness and the exposed wagons after exit.
    controls = []
    for field, y, exposed in [("RadiationFieldLarge", 1000, 1740), ("PoisonFieldLarge", 1250, 1980)]:
        spawn(field, 800, y)
        spawn(field, 800, exposed)
        controls.append(spawn("Tank_ChinaTankBattleMaster", 895, y, player="player1"))
    step(90)
    damage = health()
    assert all(damage[tank] < 500 for tank in controls), "A field failed to fire"
    assert all(damage[car["id"]] == car["max_health"] for car in train), "Field damage underground"
    step(160)
    after_radiation = health()[wagon]
    assert after_radiation < 1500, "Exposed wagon ignored radiation"
    step(90)
    assert health()[wagon] < after_radiation, "Exposed wagon ignored toxins"
    print("Train tunnel checks passed")


if __name__ == "__main__":
    exe, directory = (Path(arg).resolve() for arg in sys.argv[1:])
    fixture = Path(__file__).with_name("TrainTunnel546")
    with tempfile.TemporaryDirectory(dir=Path.home() / "Documents") as data:
        shutil.copytree(fixture, Path(data) / "Maps" / fixture.name)
        with socket.socket() as sock:
            sock.bind(("127.0.0.1", 0))
            port = sock.getsockname()[1]
        game = subprocess.Popen([exe, "-headless", "-quickstart", "-noshellmap", "-useCwd",
                                 "-userDataLeaf", Path(data).name, "-mcp", f"-mcpport:{port}",
                                 "-mcpGame", fixture.name, "-mcpPlayers", "FactionChinaTankGeneral,FactionGLA:easy",
                                 "-mcpStartPaused", "-seed", "7"], cwd=directory)
        try:
            run(game, port)
        finally:
            game.terminate()
            game.wait()
