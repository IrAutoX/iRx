# iRx

iRx is a multiplayer first-person shooter project with a native Windows client and dedicated servers for Windows and Linux.

## Components

- **iRx Client** — Windows 32-bit game client.
- **iRx Server** — dedicated server for Windows and Linux.
- **iRx SDK** — integration interfaces and supporting modules.

## Build outputs

- Windows client: `bin_win32/iRx_Client.exe`
- Windows dedicated server: `bin_win32/iRx_Server.exe`
- Linux x86_64 dedicated server: `bin_linux/iRx_Server`

The Linux server package includes its required non-system shared libraries in `bin_linux/lib`. The host system supplies glibc and its dynamic loader.

## Run

Windows:
- Start the client with `irx.bat`.
- Start the dedicated server with `server.bat`.

Linux:
- Start the dedicated server from the repository root with `./server.sh`, or use `./bin_linux/run_server.sh` with the packaged server.

## Visual rendering

The client includes an optional GLSL post-processing pass. It applies subtle detail sharpening, restrained color grading, and vignette after the scene is rendered. It automatically falls back to the compatibility renderer when the required OpenGL shader extensions are unavailable.

The in-game console variable `irx_postfx` controls the effect:
- `irx_postfx 1` enables the enhancement.
- `irx_postfx 0` disables it.

## Compatibility and notices

Legacy map, demo, network, and URI identifiers are retained where changing them would break compatibility. Third-party copyright and license notices are preserved; review the repository's existing notices before redistribution.

## Repository

Source code and build automation are maintained in this repository. See the workflow files under `.github/workflows/` for automated Windows and Linux builds.
