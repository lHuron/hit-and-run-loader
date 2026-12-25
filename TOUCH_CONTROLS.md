# 🎮 Touch Controls - Version 0.87

---

## 🎮 Fully integrated touch controls

With version **0.87**, the Android port of *The Simpsons: Hit & Run* receives one of its most important improvements so far: **touch controls fully integrated with the original game system**.

This implementation was not easy, but it was absolutely worth it. It represents more than **100 hours of work**, research, testing and fine-tuning to make the result feel not like a simple external addition, but like a real part of the game itself.

From the beginning, the goal was clear: not to place a simple visual layer on top of the game, but to build a touch control system that respected the original engine, its internal architecture and the way the game handled input and rendering back in 2003.

That is why the touch controls have been integrated using the game’s own systems and the original tools the engine used to draw elements on screen. This helps provide a much more solid, clean and coherent experience, while keeping the best possible performance and a much more faithful integration with the game’s internal behavior.

In update **0.87.4**, the in-game minimap has been moved to provide a better experience for users playing with touch controls, preventing the position of the icons from interfering with the minimap as happened in previous versions.

## ✨ Manually designed icons

All touch icons have been designed by me using **GIMP**, carefully making sure they fit the visual style of the game and remain clear during gameplay.

The idea was not simply to place buttons on the screen, but to create a comfortable, recognizable and pleasant touch interface, especially designed for Android devices.

Each icon has been prepared with a balance between visibility, style and comfort, so the player can quickly understand each action without breaking the visual personality of the game.

## 🧠 Smart context-aware controls

The new touch controls are intelligent and can recognize the situation the player is currently in.

The system automatically switches between different layouts depending on the context:

* **Menu**
* **On foot**
* **In vehicle**

This means the controls are not static and do not always appear in the same way. The game adapts the touch layout depending on what is happening on screen.

When the player is on foot, the system can also display custom icons for the different actions the character can perform, making the experience clearer, more natural and more comfortable.

This prevents the screen from being filled with unnecessary buttons and ensures that only the controls that are actually useful appear at the right moment.

## 🛠️ Complete touch control customization

With version **0.92**, the touch control system takes another step forward by introducing a new menu that allows each user to customize the controls directly within the game in a simple and intuitive way.

This new system allows both the **position** and **size** of the touch buttons to be modified, making it possible to adapt their layout to different screen sizes, play styles, and personal preferences.

In addition, the **opacity or transparency** of the buttons can be configured manually through the following file, which is located in one of these two paths depending on the installation folder selected:

```txt
/storage/emulated/0/Android/data/com.c4rlox.simpsons/files/touch_controls/Simpsons_touch_controls_configuration.txt
```

```txt
/storage/emulated/0/c4rloxSimpsons/touch_controls/Simpsons_touch_controls_configuration.txt
```

This allows each player to create a more comfortable layout adapted to their device without losing the integration of the touch control system with the game’s original engine.

### 📍 Accessing the customization menu

The button for accessing the new customization menu is available in two locations:

* In the main options menu, inside **Homer’s house**.
* In the **3D world** pause menu, under **Options**.

> This menu has been designed to be operated entirely through the touchscreen, so it will only be available when **NO external controller is connected**.

When a physical controller is connected, the system maintains its usual behavior and hides access to the touch control editor.

### 💾 Saving changes and switching layouts

When entering the customization menu, two buttons appear at the top center of the screen.

The button on the left performs two actions at the same time:

1. Saves the changes made to the current layout.
2. Moves on to the next group of touch controls.

The layouts are displayed in the following order:

1. **On-foot controls**
2. **Vehicle controls**
3. **Menu controls**

This allows users to review and customize the game’s three main control groups independently.

After saving the third layout, all touch control groups will have been configured.

### 🔄 Resetting the controls

The **RESET** button, also located at the top center of the screen, restores the default configuration of the layout currently being edited.

Resetting only affects the current control group.

For example, if the user is editing the **vehicle controls** and presses **RESET**, only the vehicle-related buttons will be restored. The on-foot controls and menu controls will retain their customized positions and sizes.

This allows users to experiment with different configurations without losing the changes made to the other layouts.

### 👆 Moving the buttons

The touch icons can be moved freely around the screen by pressing and holding them while dragging.

The procedure is as follows:

1. Press and hold the icon you want to move.
2. Drag it to the desired position.
3. Release the icon to place it in its new location.

This system allows users to adapt the control layout to their preferences and place the buttons in the areas of the screen they find most comfortable.

### 📐 Changing the size of the buttons

The size of each button can be changed by quickly tapping its icon within the customization menu.

Each button has **11 size levels**, numbered from level `0` to level `10`.

The default level is:

```txt
Level 5
```

With each quick tap, the button size increases by **10%**, provided that the current level is lower than `10`.

The size adjustment follows a cyclical pattern:

```txt
0 → 1 → 2 → 3 → 4 → 5 → 6 → 7 → 8 → 9 → 10 → 0 → 1...
```

Therefore:

* If the button is at a level lower than `10`, it will move to the next level.
* If the button is at level `10`, the next tap will return it to level `0`.

This makes it possible to quickly cycle through all available sizes without using sliders, additional menus, or external controls.

> A quick tap changes the size of the button, while pressing, holding, and dragging allows it to be moved.

### ✥ Special behavior of the menu directional pad

The four arrows that form the directional pad in the menu control layout have an additional feature.

These arrows can be moved in two different ways:

* **Move the entire directional pad:** drag the central space formed by the four arrows.
* **Move an individual arrow:** drag the specific arrow you want to reposition, just like any other button.

Thanks to this behavior, the four arrows can either be moved together as a single group to preserve their original arrangement or positioned individually.

## ⚙️ Touch control configuration file

The position and size changes made through the menu are stored in one of these two paths, depending on the installation folder selected:

```txt
/storage/emulated/0/Android/data/com.c4rlox.simpsons/files/touch_controls/Simpsons_touch_controls_configuration.txt
```

```txt
/storage/emulated/0/c4rloxSimpsons/touch_controls/Simpsons_touch_controls_configuration.txt
```

This file also allows the opacity of the touch buttons to be adjusted manually, both in their normal state and while they are being pressed.


## 🎮 Integrated as a real controller

One of the most important aspects of this version is that the touch controls do not work like a quick external workaround. They have been integrated as if they were a **real controller available inside the game’s own input system**.

Because of this, the game can work with the touch controls in a much more natural way, while better respecting its internal input system.

The port is also able to detect whether a physical controller is connected. If the player connects a controller, the touch layout can be hidden automatically. If no controller is available, the touch icons appear so the game can be played comfortably from the screen.

This makes the experience much more flexible: you can play with touch controls whenever you want, but you can also use a physical controller without the touch interface getting in the way.

## ⚙️ Touch compatibility file: Simpsons_touch_mode.txt

Due to technical differences between Android devices, some phones may normalize touch coordinates in a different way.

To provide the best compatibility possible, I have added a file called:

```txt
Simpsons_touch_mode.txt
```

This file is located in one of these two paths, depending on the installation folder selected:

```txt
/storage/emulated/0/Android/data/com.c4rlox.simpsons/files/touch_controls/Simpsons_touch_mode.txt
```

```txt
/storage/emulated/0/c4rloxSimpsons/touch_controls/Simpsons_touch_mode.txt
```

By default, the game uses **mode 1**, which should work correctly on most devices.

However, if you notice that the touch controls do not respond properly on your phone, that touches do not correctly match the button positions, or that the touch area feels offset, you can switch to **mode 2** using this file.

This system has been added so that more devices can enjoy the touch controls correctly, even when Android or the device itself handles touch coordinates differently.

In summary:

* **Mode 1**: default mode, recommended for most devices.
* **Mode 2**: alternative compatibility mode if mode 1 does not work correctly on your phone.

## 🚀 A key improvement for Android

This update represents a huge step toward making the port much more accessible, comfortable and enjoyable on Android.

Version **0.87** does not simply add buttons to the screen: it introduces a much more serious touch architecture, designed to integrate with the game as cleanly as possible and offer a truly comfortable experience.

In fact, the result feels so natural that, in some moments, it can be just as comfortable as a traditional controller, or maybe even more comfortable. I am completely serious: it is really worth trying.

---
