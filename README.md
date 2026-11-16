# 3D Gravity Simulator

This beginner project uses GLFW for the window and input, GLAD for OpenGL functions, and a 3D N-body simulation.

## Relativity model

The force calculation includes a leading first post-Newtonian (1PN) correction to Newtonian gravity. This is useful for demonstrating small relativistic effects, such as orbital precession, while keeping the code understandable. It is not a full General Relativity solver: the program does not solve Einstein's field equations, trace light bending, or render a true curved black-hole spacetime.

The black hole has an educational capture radius so bodies can be absorbed visibly. That radius is deliberately much larger than its physical Schwarzschild radius at this simulation scale.

## NASA/JPL data

The simulator reads `solar_system.csv` at startup. That file is generated from NASA/JPL's Horizons API by `update_solar_data.ps1`.

From the project root, refresh the bodies:

```powershell
powershell -ExecutionPolicy Bypass -File .\update_solar_data.ps1
```

The downloader asks Horizons for state vectors relative to the Sun at the current UTC date. Positions are in AU and velocities are in AU/day. Masses are stored in solar masses. Horizons does not use a secret API token for this request; if you have a contact email or project address, set `HORIZONS_EMAIL` (or `HORIZONS_API_KEY` as a fallback) before running the script to help with service contact and rate-limit handling.

If the request fails or the CSV is missing, the simulator uses its built-in approximate solar-system preset.

## Build and run

```powershell
.\build.ps1
.\cutable.exe
```

You can also run `NASA: Update solar-system data` and then `Build: script (PowerShell)` from VS Code's Run Task menu.

## Controls

- `Space`: pause or resume
- `R`: reload the CSV, or reset to fallback data
- Arrow keys: orbit the camera
- `+` / `-`: zoom
- Left click: add a small orbiting body on the simulation plane
- Right click: add a black hole on the simulation plane
- `Esc`: quit

The black hole is an educational extra body and is not downloaded from Horizons. NASA/JPL vectors initialize the solar-system bodies; the simulator then advances them with Newtonian gravity plus the 1PN correction.

## Tracking positions

Every simulated body receives a unique ID. While the program runs, its positions are appended to `body_positions.csv` in the current working directory. Each row contains simulation time in days, body ID, position in AU, mass, and whether the body is a black hole. A body that is absorbed by a black hole stops producing new rows.
