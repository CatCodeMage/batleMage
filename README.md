# Battle Mage

A 3D magic combat simulator written in C++ with OpenGL 3.3. Two mages fight on their own, driven by a state machine or by a neural network trained in the project itself. The combat is first simulated without graphics and then replayed in a 3D arena, where it can be filmed with several cameras and exported to MP4.

![Demo of a fight in the arena](demo.gif)

▶ **[Watch the full-quality demo with sound on YouTube](https://youtu.be/aSNpOmwG46k)**

Team project (6 people) for the **Visualització Gràfica Interactiva (VGI)** course at UAB, 2026.

## Features

- **Simulation decoupled from rendering:** fixed timestep and a fixed seed (`COMBAT_SEED` in `main.cpp`), so the same configuration always gives the same combat.
- **Wands and spells:** each mage carries wands built from cards (spells, modifiers and multicasts such as `double_spell`). The spells include fire ball, ice lance, lightning bolt, arcane ray, earth spike, water jet, dagger barrage, meteor, wind blade and zone spells.
- **Two kinds of AI per mage:**
  - `fsm`: a state machine (wait, chase, attack, flee).
  - `rl`: a neural network (MLP with two hidden layers of 128 and `tanh`) that picks a tactic every few tenths of a second. It is trained with REINFORCE plus a baseline against a mix of the state machine and past copies of itself.
- **Wand evolution:** a genetic algorithm can search for the cards and their order in a mage's wand.
- **3D replay:** `.obj` models and animated characters (Assimp), lighting with specular highlights, shadows, particles and spell VFX, 3D sound (miniaudio).
- **Cameras and export:** free camera, several views at once, camera shots saved on a timeline and replayed as a montage, and MP4 export.
- **Web configurator:** a small local web page to set up the combat (mode, mages, wands, AI and training) and save it to `db/combat_1.json`.

## Running it

64-bit Windows 10/11 with Visual Studio 2026 (C++ desktop workload):

1. `git clone https://github.com/CatCodeMage/battleMage.git`
2. Download the assets (models, textures and sounds are too big for the repository) from the [**Assets folder on Google Drive**](https://drive.google.com/drive/folders/1TyKfJVbbgVoxQ1-Iz-_RyKDjgv6rXk08?usp=sharing) and put its contents in `posibleProyecto/Assets/`.
3. Download **LibTorch 2.15.0 (CPU, Windows, Release)** from [pytorch.org](https://pytorch.org/get-started/locally/) and unzip it so that `posibleProyecto/libs/libtorch/include` and `posibleProyecto/libs/libtorch/lib` exist. The Final build needs it to train the AI, and it is too big for the repository.
4. Open `posibleProyecto.slnx`.
5. Select **x64** and **Final**, then run. The LibTorch DLLs are copied next to the `.exe` automatically.

Use **Debug** only if you are not going to train the AI: it does not include LibTorch, so it can play combats with already trained networks but cannot train new ones. In exchange, it opens a console with the program's messages.

The program reads `db/combat_1.json`, simulates the combat, writes the replay to `db/combate_generado.json` and opens the 3D view.

### Setting up a combat with the web page

Requires Python 3:

```
python web/server.py
```

Then open `http://127.0.0.1:8000/`, follow the steps and save. The page writes `db/combat_1.json`, which is what the program reads next time it runs.

### Training a network

With LibTorch installed (step 3 above), set a mage's controller to `train` in the web page and run **Final** (or **Entrenamiento**, which has a console) on x64.

The trained network is saved in `models/<outputName>/` (`current.bin`, snapshots and `training_log.csv`). To use it, set the mage's controller to `rl` and pick that `.bin`.

### Build configurations (x64)

| Configuration | Console | AI training | Use |
| --- | --- | --- | --- |
| Debug | Yes | No | Development and testing |
| Release | No | No | Plain combat without a console |
| Entrenamiento | Yes | Yes (LibTorch, OpenMP) | Training networks and evolving wands |
| Final | No | Yes | Final build |

## Libraries

Included in `posibleProyecto/libs/`, except LibTorch: GLFW 3.5.1, GLEW 2.3.1 (static), GLM, SOIL2 1.3.0, tinyobjloader, Assimp, nlohmann/json, Dear ImGui 1.93 (docking), tinyfiledialogs, miniaudio and LibTorch 2.15.0.

More details in [`docs/`](docs/) (in Spanish): [installation guide](docs/instalacion.html) and [technical guide](docs/tecnica.html).
