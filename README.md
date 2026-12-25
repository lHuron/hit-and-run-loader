# 🎮 Simpsons Hit & Run Android Port

> [!NOTE]
> **🧩 Mod Loader — Guía completa en español**
>
> Gestioná mods `.lmlm`, hacks integrados y sus opciones, compatibilidad y
> diagnósticos, VFS, Lua y mucho más.
>
> 👉 **[Abrir MOD_LOADER_ES.md](MOD_LOADER_ES.md)**

![Cheatsheet](logos/LayoutVehiculo.jpeg)

---

This project is an Android port of *The Simpsons: Hit & Run*.

The goal of this port is to make the game playable on Android devices while preserving the original experience.

---

For a complete installation, you must provide **your own backup copy of the PC version of the game**.

For more information, see **[INSTALLATION.md](INSTALLATION.md)**.

If you want to play **WITH TOUCH CONTROLS, IT IS VERY IMPORTANT** that you read this file **[TOUCH_CONTROLS.md](TOUCH_CONTROLS.md)**

---

## 📸 Mod Loader Screenshots

| Mods | Hacks |
| :---: | :---: |
| ![Mods tab](screenshots/mods.jpg) | ![Hacks tab](screenshots/hacks.jpg) |

| Settings | About |
| :---: | :---: |
| ![Settings tab](screenshots/settings.jpg) | ![About tab](screenshots/about.jpg) |

---

## 🤝 Community & Bug Reports

This project has been developed **entirely by myself alone**.
Because of this, there may still be **minor bugs or unexpected behaviors** that were not discovered during testing.

To make reporting issues easier and to build a community around the project, I created a **[Discord server](https://discord.gg/6Gw6jTJv8w)** where you can:

* Report bugs or issues you encounter to help improve the port.
* Share gameplay experiences, screenshots, and chat with other users.

If you encounter any problem, please **report it using the report template** available on the server.

⚠ **Before reporting a bug**, please check the **[known issues](KNOWN_ISSUES.md)** file first to avoid reporting problems that are **already documented**.

💬 **Discord Server**
[Discord](https://discord.gg/6Gw6jTJv8w)

---

## 🙏 Credits & Acknowledgements

This project started from the work done by user ZenoArrows (https://github.com/ZenoArrows), who created ports for **Nintendo Switch** and **PS Vita**.

To properly acknowledge this work, this project has been created as a fork of the original repository used as the starting point for making Android compatibility possible.

Original repository:
👉 https://github.com/ZenoArrows/The-Simpsons-Hit-and-Run

This project continues the community effort with the goal of bringing **The Simpsons: Hit & Run** to Android.

---

## Project Status

Current version: 

* ✔ Native touch controls integrated with the game and its own tools.
* ✔ New menu for configuring the position and size of the in-game touch controls. For more information, see [Touch Controls](TOUCH_CONTROLS.md).
* ✔ Story mode playable from start to finish.
* ✔ Cutscenes working correctly during gameplay.
* ✔ Support for controllers/external gamepads.
* ✔ Stable 60 FPS with VSync.
* ✔ Game physics faithful to the original version.
* ✔ Support for multiple adaptive resolutions. Check the [Installation Guide](INSTALLATION.md) file to learn how to change the resolution.

---

## Documentation

* 🧩 [Mod Loader guide (Spanish)](MOD_LOADER_ES.md)
* 📥 [How to install](INSTALLATION.md)
* 🎮 [Controller controls](CONTROLLER_CONTROLS.md)
* 📱  [Touch controls](TOUCH_CONTROLS.md)
* 📌 [Latest version news](CHANGELOG.md)
* ⚠  [Known issues](KNOWN_ISSUES.md) 
* 📊 [Current port status in depth](FEATURES.md)
* 🎮 [Cheats](CHEATS.md) 
* 🚧 [Future work](FUTURE_WORK.md)

---

## 📱 Minimum Requirements

* **Android 7.0 or higher**

Testing across multiple Android devices indicates that **minimum acceptable performance** is achieved on hardware with specifications similar to the following:

* **CPU:** MediaTek Helio P35
* **GPU:** PowerVR Rogue GE8320
* **RAM:** 3 GB, although it may also work correctly with **2 GB**

As a reference, the game has been tested on a **Vivo Y01**, where it is **fully playable and enjoyable**.

Devices with equal or better specifications will likely provide better performance.

---

## Built With

* Android Studio
* SDL
* CMake
* FFmpeg
* NDK

---
