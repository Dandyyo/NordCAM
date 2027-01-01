This page gets NordCAM running on your computer. After that, [make your first part](Your-first-part).

## Install

1. Download the zip for Linux or Windows from [Releases](https://github.com/Dandyyo/NordCam/releases).
2. Unpack the **whole folder** to a place where you can write, for example under Documents. Do not use Program Files.
3. Start `nordcam` (Linux) or `nordcam.exe` (Windows). Nothing else is installed.

| System | Needs |
|---|---|
| Linux | Ubuntu 24.04, Arch, or newer. X11 or XWayland, and a graphics driver with OpenGL. |
| Windows | Windows 10 or 11, 64-bit. The program is not signed, so Windows may ask for permission the first time. |

> [!NOTE]
> The window has not been tried on an ordinary Windows computer yet.

**Release 0.3.0 has everything up to revision 64.** To use newer revisions before the next release, [build from source](Building-from-source). This wiki follows the newest code, so it can describe more than the release has.

## Choose the language

NordCAM starts in Norwegian. Choose **Fil → Innstillinger… → Språk → English**. In English the same place is **File → Preferences… → Language**.

This wiki uses the English names.

## Choose your settings

**File → Preferences…** has the settings for the program itself. They are the same for every part.

| Setting | What it does |
|---|---|
| **Language** | Norwegian or English. |
| **Interface** | **Level 1 (simple)** hides **Coordinates**, **Dimensions**, **Solids** and **Body bag** from the toolbar. **Level 2 (everything)** shows them. |
| **Draw with the NVIDIA card** | On a computer with two graphics cards, the view turns more evenly with the faster one, but it uses more power. It counts from the next start. The row is only there on Linux, when NordCAM can choose the card. On Windows, choose the card for the program in the display settings. |
| **Write comments for each operation** | Writes the comment of each operation in the NC program. |
| **Open posted programs in** | The built-in editor, ChipHappens, the default program for the file type, or another program. |
| **ChipHappens** | Where that program is. Shown when it is chosen above. |
| **Other program** | The command that starts your own editor, such as `notepad++ {file}`. `{file}` is replaced by the file name. Without it, the file name is added last. |
| **Folder of the machine** | The folder the machine reads programs from. **Post** can put a copy there. |

**Help → About** tells which version you have, and which graphics card draws. If it says *llvmpipe*, the processor draws, and a graphics driver is missing.

## Choose the colours

**View → Colours** has **Dark**, **Light** and **Same as the desktop**.

## Turn on the balloons

Press **Balloons** in the toolbar, or **Ctrl+B**. NordCAM then explains whatever the mouse points at: buttons, fields, menus, columns and markers. Leave them on while you learn the program.

## Update to a new version

1. Unpack the new version in a folder of its own.
2. Copy the files you have made or changed in `posts`, `mdd` and `jaws` from the old folder to the new one.
3. Start the new version. Your settings are in your user folder, and come along by themselves.

When several computers share a folder with a library, update all of them at the same time. See [Files and versions](Files-and-versions#files-from-a-newer-nordcam).
