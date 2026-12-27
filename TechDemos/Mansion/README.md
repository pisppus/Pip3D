<h1 align="center">Mansion</h1>

<p align="center">
  <strong>English</strong> &nbsp;&nbsp; <a href="README.ua.md">Українська</a> &nbsp;&nbsp; <a href="README.ru.md">Русский</a><br>
  <sup>▔▔▔▔&nbsp;&nbsp;&nbsp;&nbsp;&nbsp;&nbsp;&nbsp;&nbsp;&nbsp;&nbsp;&nbsp;&nbsp;&nbsp;&nbsp;&nbsp;&nbsp;&nbsp;&nbsp;&nbsp;&nbsp;&nbsp;&nbsp;&nbsp;&nbsp;&nbsp;&nbsp;&nbsp;&nbsp;&nbsp;&nbsp;&nbsp;&nbsp;&nbsp;&nbsp;&nbsp;&nbsp;&nbsp;&nbsp;&nbsp;&nbsp;&nbsp;&nbsp;&nbsp;&nbsp;&nbsp;&nbsp;&nbsp;&nbsp;&nbsp;&nbsp;&nbsp;&nbsp;&nbsp;&nbsp;&nbsp;&nbsp;&nbsp;</sup>
</p>

**Mansion** is an interactive first-person tech demo for Pip3D. Walk from the stained-glass hall down to the wine cellar. Dust drifts through shafts of light, and a heavy chandelier hangs from a chain above the hall's marble floor. A single ESP32-S3 renders the scene in real time without a GPU or PSRAM.

<p align="center">
  <img src="Media/Mansion%20Tour.webp" alt="The grand hall" width="90%">
</p>

## How it is drawn

The house lighting is calculated in advance with path tracing. Moonlight, lamps, candles and fire illuminate the rooms, while light bouncing off the walls carries their colour onto nearby surfaces. The finished lighting and soft shadows are stored in textures. The revolver uses the same approach.

Pip3D draws the geometry, reflections on parquet, volumetric shafts with drifting dust, fire, smoke and bullet marks in real time. Reflections use the depth buffer and precomputed environment maps. The engine also simulates the doors, chandelier and debris, and applies bloom and MLAA antialiasing.

An adjoining room is visible only through an open passage. The engine limits rendering to that opening. Textures are stored in cache-line-sized blocks to reduce the time spent waiting for reads from flash.

> **Performance**
>
> The frame rate can drop while walking through the main hall. In measurements, reading textures and geometry from flash took about half the frame time.

## The house

The grand hall sits at the centre of the house. A staircase leads up to the gallery, a chandelier hangs above the marble floor, and light enters through the stained-glass windows. From upstairs you can look over the hall and see the doors to the adjoining rooms.

<p align="center">
  <img src="Media/Grand%20Hall.webp" width="45%">&emsp;&ensp;<img src="Media/Hall%20Gallery.webp" width="45%">
</p>

One of those doors opens into the library. Tall bookcases line the walls, a desk stands by the window, and a chess table sits near the chairs. Warm lamplight falls across the parquet floor and rugs.

<p align="center">
  <img src="Media/Library%20Desk.webp" width="45%">&emsp;&ensp;<img src="Media/Library%20Chess.webp" width="45%">
</p>

In the dining room, a long table is set with candles. Chairs stand by the fireplace, where the warm firelight meets light from the windows. You can walk around the room and see it from different angles.

<p align="center">
  <img src="Media/Dining%20Room.webp" width="45%">&emsp;&ensp;<img src="Media/Dining%20Table.webp" width="45%">
</p>

Under the stairs, a passage descends into the wine cellar. Stone walls replace the wood of the rooms above, and bottles, racks and crates line the passages. You can move between the rooms without loading screens.

<p align="center">
  <img src="Media/Cellar%20Armour.webp" width="45%">&emsp;&ensp;<img src="Media/Wine%20Cellar.webp" width="45%">
</p>

## Getting started and controls

On hardware, use an ESP32-S3 board with 16 MB of flash and a 480×320 display. To run the same code in the PC simulator, use this command from the Pip3D root directory:

```bash
python Tools/Simulator/Sim.py TechDemos/Mansion/Mansion.cpp
```

To control the board from a computer, run `python TechDemos/Mansion/Remote.py`. It sends keyboard and mouse input over the serial port.

The doors are simulated with physics. Press `E` or push one open, and it swings on its hinges before slowly closing. Shots leave marks on surfaces, while dust and splinters take on the colour of the material they came from.

A well-aimed shot puts out a candle. It lights again after about 25 seconds. Break the chain in the hall and the chandelier crashes to the floor. Press `K` to hang it back up. In the cellar, you can shatter bottles and break crates into planks.

Press `T` for a camera tour, or leave the demo idle for 45 seconds to start it automatically.

| Controls | Action |
|:---|:---|
| <kbd>W</kbd> <kbd>A</kbd> <kbd>S</kbd> <kbd>D</kbd> + mouse | Move and look |
| <kbd>Shift</kbd> / <kbd>Ctrl</kbd> / <kbd>Space</kbd> | Run / crouch / jump |
| <kbd>Left click</kbd> / <kbd>R</kbd> | Shoot / reload |
| <kbd>E</kbd> | Open or close a door |
| <kbd>K</kbd> | Rehang the chandelier |
| <kbd>T</kbd> | Start the camera tour |

<p align="center">
  Distributed under the MIT License.
</p>
