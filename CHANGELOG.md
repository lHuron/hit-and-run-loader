# 📝 Changelog - Simpsons Hit & Run Android Port

---

## Version 0.94 - Install outside Android/data and vehicle turn animation fix

Players can now choose where to install the game files:

1. `Android/data/com.c4rlox.simpsons/files`, as before.
2. `/storage/emulated/0/c4rloxSimpsons`, for easier installation, since Android blocks or restricts convenient access to `Android/data` on many devices.

To use the second folder, the user must grant the app the required storage permissions. The choice is made implicitly by not granting those permissions, in which case the game uses `Android/data/com.c4rlox.simpsons/files`. If permissions are granted, the game uses `/storage/emulated/0/c4rloxSimpsons` and will not search for or read files from `Android/data/com.c4rlox.simpsons/files`.

Thanks to **whyhuron**, the character's vehicle turning animation has also been fixed. Due to a programming error by the original developers, this animation was disabled in the PC version and only worked correctly in the console versions.

## Version 0.93 - OpenGL ES Lighting Fix and Performance Improvements

A visual issue affecting the **OpenGL ES** renderer (used on Android) has been fixed. This issue caused certain game elements to appear with excessive brightness or incorrect lighting.

The root cause was the handling of materials configured as **unlit**. Before this change, the *vertex shader* always executed lighting calculations, regardless of whether a material was supposed to receive lighting or not.

This update also improves performance, as unlit materials no longer need to process lighting calculations. As a result, a significant amount of unnecessary work is eliminated, leading to better performance and lower battery consumption while the game is running.

With this fix, every game element is now rendered with the correct brightness. Additionally, the excessive brightness affecting in-game cinematics when played from the options menu has also been corrected, as they were impacted by the same lighting issue.

The changes introduced in this update also improve the overall performance of the game's particle effects, since these particles are composed of small polygons that are considered unlit. By skipping unnecessary lighting calculations, the device performs considerably less work and avoids costly operations.

In summary, this update fixes the excessive brightness present in previous versions while significantly improving performance through a deep optimization of the game's graphics backend. From now on, a large number of vertices belonging to unlit polygons will no longer execute expensive lighting calculations in the *vertex shader*, reducing GPU workload and lowering power consumption. As a result, even on devices where the game was already running correctly, this optimization helps reduce battery usage and further improves the overall efficiency of the graphics engine.

## Version 0.92.2 - Minigame Touch Control Customization

An option to access the touch control editor has been added to the **minigame pause menu**.

This editor allows players to customize the **position** and **size** of the minigame (vehicle minigame) touch controls, working in the same way as the main customization menu introduced in version **0.92** for the **on-foot**, **vehicle**, and **menu** layouts.

The **RESET** button restores only the minigame touch control layout.

## Version 0.92.0.1 - Statistics Book menu from the main menu fixed (Homer’s house)

A fix has been implemented for this screen. Previously, it used its own duplicated touch menu based on the standard menu layout.

However, after introducing touch control customization, any changes made to the menu layout would not be applied to the Statistics Book screen. This happened because, in practice, the game treated the Statistics Book as a separate touch layout.

This issue has now been fixed, and the Statistics Book currently uses the same touch layout as the rest of the menu screens.

It also continues to include two invisible buttons:

* Pressing the **left half of the screen**, without touching any other button on the Statistics Book screen, registers an **L1/LT** input, allowing you to view the previous level.
* Pressing the **right half of the screen** registers an **R1/RT** input, allowing you to view the statistics for the next level.


## Version 0.92 - New touch control customization menu.

Version **0.92** adds the ability for end users to customize the in-game touch controls easily and intuitively. Both the size and position of the in-game buttons can be modified, while the opacity (transparency) of the touch buttons can be adjusted through the following file:

```txt
Android/data/com.c4rlox.simpsons/touch_controls/Simpsons_touch_controls_configuration.txt
```


## Accessing the customization menu

The button used to access this new menu is available in the following locations:

- In the main options menu, inside **Homer's house**.
- In the **3D world** pause menu, under **Options**.


> This menu has been created entirely using touch controls, so it will only be available when **NO external controller is connected**.

## General operation

After entering the customization menu, two buttons will appear at the top center of the screen:

### Save and continue

The button on the left allows you to:

1. Save the changes made to the current touch control layout.
2. Move on to the next control layout.

The layouts are displayed in the following order:

1. **On-foot controls**
2. **Vehicle controls**
3. **Menu controls**

After completing the third layout, all available touch control groups will have been configured.

### Reset controls

The **RESET** button, also located at the top center of the screen, restores the default configuration of the layout currently being displayed.

Resetting only affects the current layout.

For example, if you are editing the **vehicle controls** and press **RESET**, only the vehicle controls will be restored to their default configuration. The on-foot controls and menu controls will retain their current configuration.

## Moving the controls

The different icons can be moved freely around the screen using the following gesture:

- Press and hold the icon.
- Drag it to the desired position.
- Release the icon to place it in its new position.

This system allows each user to adapt the control layout to their own preferences and needs.

## Changing the size of the controls

The size of each button can be changed by quickly tapping its icon.

Each button has **11 size levels**, numbered from level `0` to level `10`.

The default level is:

```txt
Level 5
```

With each quick tap, the button size will increase by **10%**, provided that its current level is lower than `10`.

The behavior is cyclical:

```txt
0 → 1 → 2 → 3 → 4 → 5 → 6 → 7 → 8 → 9 → 10 → 0 → 1...
```

Therefore:

- If the button is at a level lower than `10`, it will advance to the next level.
- If the button is at level `10`, the next tap will return it to level `0`.


## Special behavior of the menu arrows

The four arrows that form the directional pad in the menu control layout have an additional feature.

They can be moved in two different ways:

- **Move the entire directional pad:** drag the central space formed by the four arrows.
- **Move an individual arrow:** drag the specific arrow you want to reposition, just like any other button.

This makes it possible to move all four arrows together as a single group or adjust the position of each arrow individually.

---



## Version 0.91.0.1 - Touch Navigation in the Statistics Book

Version **0.91.0.1** adds the ability to navigate correctly on the level statistics book screen, allowing you to switch between levels by tapping the right or left half of the screen.

Now, tapping the **right half** displays the statistics for the next level, while tapping the **left half** displays the statistics for the previous level.

## Version 0.91 - Extra match mini-game enabled
Version **0.91** enables the extra match mini-game, allowing you to enjoy it with a touch layout adapted for this mini-game.

## Version 0.90 — Fixed cutscenes and stable 60 FPS

Version **0.90** is an important update focused on improving the overall performance and fidelity of the Android port compared to the original behavior of the game.

This version introduces a new stable **60 FPS** limiting system, fixes visual issues during cutscenes, and improves the game’s behavior in several areas related to internal synchronization and 3D world loading.

---

## ⚡ New stable 60 FPS limit

One of the main improvements in this version is the implementation of a much more stable and precise **60 FPS** limit.

In previous versions, due to a small inaccuracy in the FPS calculation, the game could run at approximately **62 FPS** instead of staying exactly at **60 FPS**.

Although this difference may seem small, it affected several internal parts of the game, since the original engine is closely tied to the update rate, resulting in a more stable experience that is more faithful to the behavior of the game on the original platforms.

---

## 🚀 Performance and stability improvements

Thanks to the new stable **60 FPS** limiting system, this version also includes important performance and stability improvements.

The improvements achieved include:

* ✔ The loading screen when entering the 3D world is now faster.
* ✔ The game maintains a more stable execution rhythm.
* ✔ Small irregularities caused by an incorrect FPS rate have been reduced.
* ✔ The internal behavior of the game is more faithful to the original version.
* ✔ The game physics now behave correctly and consistently.
* ✔ The excessive brightness present in previous versions has been reduced.

---

## 🎬 Fixed cutscenes

This version also fixes the visual issues related to cutscenes.

Previously, some cutscenes could show remnants of the previous frame or cause small visual glitches when playback started.

In version **0.90**, the game correctly clears the previous frame before displaying the cutscene, preventing previous images from being dragged onto the screen.

In addition, black side bars have been added during playback, improving the visual presentation of the cutscenes and preventing scaling or display issues on Android.

This fix has been safely implemented using the game engine’s own graphics tools.

---

## ✨ Version 0.90 summary

* ✔ New stable and precise **60 FPS** limit.
* ✔ Fixed the issue where the game could run at approximately **62 FPS**.
* ✔ Improved overall game stability.
* ✔ Performance improvements related to the engine’s internal synchronization.
* ✔ Loading into the 3D world is now faster.
* ✔ Game physics are more faithful to the original behavior.
* ✔ Reduced the excessive brightness present in previous versions.
* ✔ Fixed cutscenes.
* ✔ Correct clearing of the previous frame before playing a cutscene.
* ✔ Added black side bars during cutscenes.



##  Version 0.87.4

Version **0.87.4** is an update focused on improving the gameplay experience on Android, especially for users who play with **touch controls**, while continuing to polish the coexistence between touch controls, external gamepads and in-game configuration options.

This update includes important changes related to the **minimap**, gamepad vibration settings, camera inversion and several internal optimizations to the touch/gamepad system.

---

## 🗺️ Minimap moved when using touch controls

A **very important** modification in this update is the **implementation of a system to move the in-game minimap** when the user plays with touch controls.

In previous versions, the original position of the minimap could visually interfere with some touch control icons, making certain areas of the screen feel more crowded or less comfortable during gameplay.

In version **0.87.4**, the minimap is moved to the upper-right area of the screen when touch controls are used, providing a better visual experience and preventing the touch icons from interfering with the minimap.

---

## ⚙️ Gamepad vibration and camera inversion options inside the game

In this version, the ability to enable or disable some important port options directly inside the game has been added:

* Enable or disable **gamepad vibration**.
* Enable or disable the option to **invert the camera**.

To achieve this, the user must have the following file modified:

```txt
Android/data/com.c4rlox.simpsons/files/art/frontend/scrooby/ingame.p3d
```

More specifically, the **Settings** menu screen from the console version must be used, since the original 2003 PC version did not include these two options inside its configuration menu.

This allows the user to modify these settings in a more convenient way, without relying only on manual changes before starting the game.

If the user does not have this mentioned modification applied to the Settings menu inside the ingame.p3d file, the change can still be made before launching the game by modifying this file:

```txt
Android/data/com.c4rlox.simpsons/files/Simpsons_configuration/Simpsons_configuration.txt
```

---

## 🎮 Respecting the original minimap position when using an external gamepad

The system has been designed to respect the original 2003 game experience as much as possible.

For this reason, if the user connects an **external gamepad**, the minimap returns to its original position.

This means that the minimap is only moved when it is actually necessary, that is, when the player is using touch controls.

In this way, the Android version adapts the interface when playing with the touchscreen, but preserves the full original HUD position when playing with an external gamepad.

---

## 📱 Touch Start button adjustment

The **touch Start** button has been moved to the left side of the screen.

Thanks to this adjustment, the touch control layout is better integrated with the new minimap layout.

---

## 🎮 Touch control optimization

This version includes internal optimizations to the touch control system.

Although the final user will probably not directly notice most of these optimizations, they are important for keeping the architecture cleaner, more stable and more efficient.

---

## 🎮 Touch/gamepad system optimization

The system responsible for managing the coexistence between **touch controls** and an **external gamepad** has also been optimized.

When the user plays with a gamepad, the system can avoid unnecessary work related to touch controls. This helps make the internal logic more efficient and prevents both systems from competing with each other.

---

## 🔌 Improvements when connecting and disconnecting a gamepad in-game

The system for connecting and disconnecting external gamepads inside the game has been optimized.

This improvement especially affects cases where the user connects or disconnects a gamepad while already inside the game.

In this version, switching from **gamepad mode** to **touch controls mode** after disconnecting the gamepad is faster than in previous versions.

This allows the player to use the touch controls again with less waiting time after disconnecting the external gamepad.

---

## ⚡ Improvements designed for more limited devices

It is worth mentioning that these optimizations, except for the improvement related to faster switching back to touch mode after disconnecting the gamepad, will probably not be very noticeable for the final user on powerful devices.

However, they are important changes to keep polishing the port little by little.

The idea is that accumulated small optimizations may eventually benefit more limited devices, such as some **Smart TVs**, older phones or less powerful Android devices.

Even if each improvement may seem small on its own, keeping the system cleaner, more stable and more efficient helps improve the overall quality of the port in the long term.

---

## ✨ Version 0.87.4 summary

* ✔ Added the ability to enable or disable gamepad vibration from inside the game.
* ✔ Added the ability to enable or disable camera inversion from inside the game.
* ✔ **Minimap moved** when using touch controls. [**Touch controls**](TOUCH_CONTROLS.md)
* ✔ The minimap returns to its original position when playing with an external gamepad.
* ✔ Moved the **touch Start** button to the left side to avoid interfering with the minimap.
* ✔ Moved the **brake** button in vehicles slightly to the right.
* ✔ Increased the size of the **brake** button in vehicles.
* ✔ Optimized touch controls.
* ✔ Optimized the touch/gamepad system when the user plays with an external gamepad.
* ✔ Optimized the in-game gamepad connection and disconnection system.
* ✔ Faster switching from gamepad mode to touch controls mode after disconnecting the gamepad inside the game.
* ✔ Internal improvements designed to continue polishing performance on more limited Android devices.



##  Version 0.87.2

Version **0.87.2** is an update focused on improving the comfort of the touch controls, adding new configuration options, and fixing some unwanted behaviors detected after version 0.87.

Although this is a minor update, it includes important changes to make the Android gameplay experience more comfortable, precise, and configurable.

---

## 🎮 Improvements to the Virtual Joystick on Foot

The behavior of the **virtual joystick when the character is on foot** has been improved.

In previous versions, the touch joystick had an excessively large dead zone, which could make character movement feel less precise or somewhat uncomfortable in certain situations.

In this version, that excessive dead zone has been reduced, making on-foot controls more comfortable, more responsive, and more precise when playing directly from the touch screen.

---

## 🎮 Improvements to Detection Between External Gamepad and Touch Controls

The external gamepad detection system has been improved, allowing the controller to be recognized and mapped more quickly. As a result, when the user connects a gamepad during gameplay, it can now be used a few seconds earlier than in previous versions.

This was made possible by improving the entire system responsible for detecting whether an external gamepad is available. Based on that detection, the game decides whether to show the touch controls on screen or disable them and give priority to the external gamepad.

This architectural improvement also prevents the touch controls from appearing when starting the game with a gamepad already connected, instead of waiting until the user presses a gamepad button for the first time as happened before.

A bug has also been fixed where, if the player entered the game with a gamepad already connected and then touched the screen, the touch controls would appear and respond to touch input. This behavior was not intended when an external gamepad was already available.

---

## ⚙️ New Configuration Option in the Pause Screen

A new **configuration** option has been added inside the in-game pause screen.

From this new section, users can modify some port settings according to their preferences without having to completely leave the gameplay experience.

This makes the Android version more flexible and better adapted to each player’s preferences.

---

## 📝 Additional Configuration Through an External File

Because the user provides the assets from the original PC version, and that 2003 version did not include menu options to enable or disable vibration or invert the camera, these settings have been added through an external configuration file.

The file is located at the following path:

```txt
Android/data/com.c4rlox.simpsons/files/Simpsons_configuration/Simpsons_configuration.txt
```

From this file, before launching the game, the user can choose:

* Enable or disable gamepad vibration.
* Invert or not invert the camera on the X axis.

This allows modern configuration options to be added while respecting the limitations of the original PC version assets.

---

## 📳 Fix for Unwanted Phone Vibration

A bug has been fixed that caused the phone itself to vibrate on some devices.

This behavior was not intentional and was not part of any planned feature of the port. The phone vibration was an unwanted effect that only occurred on certain devices, so it has now been removed.

Configurable vibration remains available only for compatible gamepads through the corresponding option in the configuration file.

---

## ✨ Version 0.87.2 Summary

* Improved the virtual joystick when playing on foot.
* Reduced the excessive dead zone of the touch joystick.
* Made on-foot movement more comfortable and precise.
* Added a configuration option in the in-game pause screen.
* Added an external configuration file for options not available in the original PC assets.
* Added an option to enable or disable gamepad vibration.
* Added an option to invert the camera on the X axis.
* Fixed a bug that caused unwanted phone vibration on some devices.
* Fixed a bug where touch controls and an external gamepad could both remain active when the gamepad was connected before entering the game.



##  Version 0.87

Version **0.87** represents one of the most important updates so far for the Android port of *The Simpsons: Hit & Run*.

This version mainly focuses on improving the gameplay experience on mobile devices, making the port more comfortable, more accessible and much more enjoyable for players who want to play directly using the touchscreen.

---

## 🎮 Fully integrated touch controls

The biggest new feature in this version is the addition of **touch controls fully integrated with the original game system**.

This is not just a simple layer of buttons placed on top of the game. The touch controls have been integrated while respecting the internal architecture of the original engine, using the game’s own input system and the tools the engine used to draw elements on screen.

This allows the experience to feel much cleaner, smoother and more coherent, while maintaining the best possible performance and making the touch controls feel like a real part of the game.

The touch controls are intelligent and can adapt to the player’s context, automatically switching between menu, on-foot and vehicle layouts. The port can also detect whether a physical controller is connected, showing or hiding the touch controls when needed.

For full details about this new architecture, the icons, the layouts and the touch compatibility file, please visit:

* 📱 [Touch controls](TOUCH_CONTROLS.md)

---

## 📱 Improved fullscreen support

An important improvement has also been added regarding **fullscreen mode**.

On some Android devices, fullscreen was not applied correctly, which could cause the game to not use the entire screen or make system bars appear when they should not.

With this update, fullscreen support has been improved to provide a more immersive, cleaner and more pleasant experience on devices where it was not working correctly before.

---

## ✨ Version 0.87 summary

* Added fully integrated touch controls using the original game system.
* Added intelligent layouts for menu, on-foot gameplay and vehicle gameplay.
* Added physical controller detection to automatically show or hide the touch controls.
* Added custom touch icons.
* Added a touch compatibility file for devices that normalize touch coordinates differently.
* Improved fullscreen support on devices where it was not applied correctly.

Version **0.87** is a huge step toward making the port feel much more comfortable and natural on Android. It is an update designed to make playing on mobile feel better, more integrated and much closer to a native experience.

---
