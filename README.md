# Auto Refresh Rate v3.0

A standalone native Windows utility for switching between existing monitor display modes at sign-in and after a configurable delay.

- Select an active monitor, an existing resolution and a supported refresh rate for each stage.
- The lists are populated by Windows; no custom modes, raw modes, EDID modifications, or driver overrides.
- On sign-in, the startup mode is applied; the delayed mode replaces it after the selected number of minutes (default: 5).
- Use **Test startup** or **Test delayed** to apply the corresponding mode temporarily. Choose **Keep** to save it permanently, or let the 15-second timer restore the previous mode.
- **Save & start timer** saves settings, enables startup, and starts the timer immediately. **Disable startup** cancels the pending timer without changing your current mode.
- The previous v2 startup registration is replaced on saving v3. Existing v2 refresh rates are used as initial selections if available at your current resolution.

Only display modes exposed by the Windows display driver at the current colour depth and orientation can be selected. Windows does not expose NVIDIA Control Panel's TV/PC grouping through this API. A missing or disconnected monitor is not silently substituted when automatic switching runs.

## Download

Download [AutoRefreshRate-v3.exe](https://github.com/KiohNZ/AutoRefreshRate/raw/main/AutoRefreshRate-v3.exe) directly, or open the [Actions](https://github.com/KiohNZ/AutoRefreshRate/actions) page, choose the latest successful **Build Auto Refresh Rate v3** run and download its Windows x64 artifact. Extract the executable and run it. No external runtime is needed.

## Build from source

Run `build-v3.bat` on Windows with Visual Studio or Build Tools and the Desktop development with C++ workload. It builds a statically linked x64 executable. The build tools are not required on PCs that run the resulting executable.

The v2 source and binary remain available in this repository for reference.
