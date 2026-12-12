# Pro HUD panel size
Extract the active Pro control-bar layouts, including the Dev UI override for `window/controlbar.wnd`. Apply `data.patch` from the root of the extracted mod data and repack the nine changed files with their original relative paths. For archives with CRLF line endings, normalize extracted text to LF first and restore the original encoding and line endings when repacking.
The source atlas remains unchanged. Its native left region and scaled right region are drawn by separate mapped images.
