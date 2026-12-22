# Graphics Processing scene

A brutalist / Soviet-era city and landscape rendered in real time with OpenGL 4.1 and C++: the Administrative Palace of Satu Mare, Genex, Hotel Panorama, Palatul Telefoanelor, Romanița, Motherland Calls, Pripyat and its power plant, with a day/night cycle, weather, traffic, pedestrians and automatic camera tours. Course project for Graphics Processing, Technical University of Cluj-Napoca.

![The Administrative Palace by day](docs/screenshots/palace_day.jpg)

| | |
| --- | --- |
| ![Genex in the evening](docs/screenshots/genex_evening.jpg) | ![The palace at night, floodlights in the fog](docs/screenshots/palace_night.jpg) |
| ![Romanița and Motherland Calls](docs/screenshots/romanita_day.jpg) | |

## Features

- **Lighting:** physically based shading (GGX / Cook-Torrance, roughness and metalness per material) with directional (sun / moon), point (all ~700 street lamps, through a grid of the lamps that reach each cell, the 4 nearest with cube shadow maps) and spot lights (floodlights), light from the whole sky (image-based: spherical harmonics of the sky and its blurred reflections), headlights and taillights of the nearest cars at night, emissive windows with rooms behind them (interior mapping), normal maps, parallax occlusion mapping on the pavers and cobblestones, triplanar mapping on the cliffs, leaves and grass lit through from behind, specular antialiasing, Fresnel reflections and screen-space reflections on glass, water and wet ground, screen-space global illumination (one bounce of the light on the screen), caustics from the lake on the walls and bridge pillars
- **Shadows:** cascaded shadow maps (3 cascades) for the sun / moon with soft shadows (PCSS), contact shadows in screen space, perspective shadow maps for the floodlights, cube shadow maps for the nearest street lamps, PCF
- **Sky and time:** a computed sky (Rayleigh and Mie scattering, ozone, a blue hour after the sunset) drawn into a cubemap as the sun moves, the night sky photo with its Milky Way, sharp twinkling stars (fewer under a full moon), shooting stars, airliners crossing high up (contrails by day, navigation lights and strobes at night), a sun that moves with the hour, windows that light up group by group in the evening, a time-lapse (a whole day in under a minute), the moon with its phases (lit from the sun, one day further each cycle) that lights the night by how full it is, four seasons (autumn colors and leaves falling from the trees, bare trees and dry grass in winter, the lake frozen)
- **Weather:** gradual transitions (the clouds close in, then the rain starts), rain and snow as GPU particles, wet surfaces, puddles with rain rings that dry back into the hollows, snow cover with the tracks of people and cars and sparkles where the sun catches it, a morning mist in the low places that lifts after sunrise, drops running on the lens and on the windows, a rainbow when the sun comes out after the rain, lightning, wind that moves trees, grass, flags, smoke, rain and blown leaves; volumetric clouds (ray marched) that drift with the wind and cast their shadows on the town; three fog modes
- **Water:** Gerstner waves on a tessellated grid (split by distance), color by depth, foam along the shores, three layers of ripples, planar reflections; in winter cracked ice with drifts of snow
- **Post-processing (HDR):** ambient occlusion (GTAO or SSAO), god rays, volumetric light in the fog (floodlights, and cones of the street lamps and headlights in fog, rain and mist), bloom, lens flare, auto exposure, ACES tone mapping, MSAA, TAA or FXAA, camera motion blur, contrast-adaptive sharpening, color grades from 3D lookup tables, vignette, chromatic aberration, dirt on the lens lit by the bloom, depth of field with hexagonal bokeh (photo mode), heat haze above the power plant on hot days, a "Russian winter" color grade, debug views (depth, normals, SSAO, cascades...)
- **Scene:** instanced grass, flowers and birds (boids), traffic on a lane graph with traffic lights at the junctions, trolleybuses, pedestrians who wait at the lights and cross the road, as many cars and people as the hour brings (rush hours, empty nights), a broken street lamp that flickers, fireworks over the palace square at night (bursts that light the town, bangs that arrive late), hierarchical animations (Ferris wheel, revolving restaurant), 3D sound (cars, birds, thunder, fireworks heard from where they are; the palace tower's bell strikes the hours, an owl at night, the dawn chorus, crickets on warm nights)
- **Performance:** frustum culling per mesh, occlusion culling with hardware queries (the town in 60 m tiles), a static shadow cache (sun cascades and floodlights), instancing for trees, cars, people and lamps, small-detail culling, level of detail with dithered crossfade, near-to-far sorting, quality presets; each can be switched off in the panel and measured in the built-in GPU profiler
- **Camera:** first-person camera with collisions; tours: through the town (Catmull-Rom), the landmarks, two flights over the map (north - south, east - west); 9 saved camera positions; a photo mode; a benchmark (the town tour, average FPS, 1% low and time per pass, written to `benchmark.txt`)
- **UI:** a loading screen, a menu (Esc) with every setting in tabs and the keys, a split screen that shows an effect on one side and off on the other, a small overlay (FPS, profiler), a map with teleport, shaders reloaded without a restart (F5)

## Controls

| Key | Action |
| --- | --- |
| W A S D + mouse | move and look around (Shift: faster) |
| Esc | menu: options, keys, quit |
| Q | quit |
| M | show / hide the cursor (to click on the map) |
| H | show / hide the overlay (FPS, profiler) |
| Ctrl + 1...9, Shift + 1...9 | save the camera position, go back to it |
| 1 / 2 / 3 | solid / wireframe / points |
| 4 | flat / smooth shading |
| N, L | day / night, pause the cycle |
| F, P, K | fog, rain, snow |
| T, Y | town tour, landmark tour |
| U, I | flight north - south, flight east - west |
| G | quality preset (Low / Medium / High) |
| O, B | shadows, antialiasing |
| C, V | collisions, traffic |
| Arrows, comma / period, Z / X, R | move, rotate, scale, reset Palatul Telefoanelor |
| F2 | screenshot, saved in `screenshots/` |
| F3 | debug view (depth, SSAO, bloom, normals, cascades...) |
| F4 | photo mode (- / = blur) |
| F5 | reload the shaders |
| Tab | map (click to go there) |
| F11 | fullscreen |

Settings and the camera position are saved in `settings.ini` next to the exe when the program closes, and restored at the next start; delete the file to go back to the defaults.

## Building

Visual Studio 2022 (toolset v143), configuration **Release x64**.

The project links GLFW and GLEW statically and uses GLM. `Proiect.vcxproj` points to the course's `OpenGL_dev_libs` folder with an absolute path: change **C/C++ → Additional Include Directories** and **Linker → Additional Library Directories** to where those libraries are on your machine.

ImGui, miniaudio, stb_image and tinyobjloader are included in the repository.

## Running

Keep the `models/`, `shaders/` and `sounds/` folders next to `Proiect.exe`: the program loads them by relative paths. The music of the tours (`sounds/kletka.mp3`) is not in the repository; without it the tours run silent.

A ready-to-run Windows build is attached to the [releases](../../releases).

## Project structure

| Module | What it does |
| --- | --- |
| `main.cpp` | creates the window, initializes the modules, runs the frame loop |
| `App` | shared state: window, camera, matrices, frame time, main shader; framebuffer helpers |
| `Scene` | the models, where they stand, the moving landmarks, the town's props and trees |
| `Traffic` | cars, trolleybuses, traffic lights, pedestrians and crosswalks |
| `Lighting` | time of day, moon and seasons, lights and the street lamp grid, fog, skybox, shadow maps |
| `Atmosphere` | the computed sky and the sky's light (spherical harmonics) |
| `Waves` | the lake as tessellated Gerstner waves |
| `Weather` | rain, snow, wind, lightning, rainbow |
| `Grass`, `Smoke`, `Birds`, `Fireworks`, `SnowTracks`, `Sound` | grass and flowers, power plant smoke, flocks, fireworks, tracks in the snow, 3D sound (the bell and the owl: `tools/sounds_extra.py`) |
| `Renderer` | view modes, culling, level of detail, the draw list, the passes, water reflections |
| `PostProcess` | GTAO / SSAO, SSGI, god rays, volumetric light, bloom, exposure, TAA, motion blur, tone mapping, color grade, lens effects, FXAA, sharpening |
| `Controls`, `Collision`, `Tour`, `Benchmark`, `Compare`, `UI` | keyboard and mouse, saved positions, collisions, camera tours, the benchmark, the split screen, the menu and the overlay |
| `shaders/` | GLSL 4.1; `basic/` and `common/` are included with `#include` (expanded by `Shader.cpp`) |
| `tools/` | Python scripts that generate the town, the roads, the details and the textures offline |

## Credits

The third-party models and textures are listed, with their licenses, in the `CREDITS.txt` files in `models/`. The folders without one hold models generated by the scripts in `tools/`.
