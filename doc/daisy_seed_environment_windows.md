# Daisy Seed C++ environment on Windows

This procedure is for the projects in `C:\dev\TheMagicKeys\daisy_seed`. Their Makefiles expect the Daisy libraries at `C:\dev\daisy_seed\libDaisy` and `C:\dev\daisy_seed\DaisySP`.

## 1. Install the Windows tools

1. Install [Git for Windows](https://gitforwindows.org/). It provides Git Bash.
2. Install the official [Daisy Toolchain for Windows](https://daisy.nyc3.cdn.digitaloceanspaces.com/installers/DaisyToolchain-1.1.0-win64.exe). This supplies the ARM compiler and Daisy build/flash tools.
3. Install Visual Studio Code if it is not already installed.
4. In VS Code, install the **C/C++** extension by Microsoft. Install **Cortex-Debug** by marus25 only if using an ST-Link debugger.
5. In VS Code, select **Terminal > Select Default Profile > Git Bash**, then open a new terminal. Restart VS Code after installing the toolchain so its PATH changes are picked up.

## 2. Put the Daisy libraries where this project expects them

The project Makefiles use relative paths that resolve to `C:\dev\daisy_seed\libDaisy` and `C:\dev\daisy_seed\DaisySP` when the repository is at `C:\dev\TheMagicKeys`.

Best option: copy the working `libDaisy` and `DaisySP` folders from the original PC into those exact locations. This preserves the versions that were used to build the project.

If those folders are not available, clone the upstream repositories in Git Bash:

```bash
mkdir -p /c/dev/daisy_seed
cd /c/dev/daisy_seed
git clone --recurse-submodules https://github.com/electro-smith/libDaisy.git libDaisy
git clone --recurse-submodules https://github.com/electro-smith/DaisySP.git DaisySP
```

The repository may redirect from `electro-smith` to the current `daisyaudio` organization. If the project then reports missing or changed APIs, use the library revisions from the original PC rather than changing the project source blindly.

## 3. Check the toolchain

Open a new Git Bash terminal and run:

```bash
arm-none-eabi-g++ --version
make --version
dfu-util --version
```

Each command should print a version. If a command is not found, restart VS Code/Windows first; if it is still missing, rerun the Daisy Toolchain installer and confirm its tools are on PATH.

## 4. Build the libraries and one project

In Git Bash:

```bash
cd /c/dev/daisy_seed/libDaisy
make
cd /c/dev/daisy_seed/DaisySP
make
cd /c/dev/TheMagicKeys/daisy_seed/play_notes_from_midi_file
make clean && make
```

A successful build should produce firmware files in that project's `build` directory. The other project folders can be built the same way by changing to their directory and running `make clean && make`.

## 5. Optional: upload over USB

Connect the Daisy Seed by USB and enter bootloader mode: hold **BOOT**, press and release **RESET**, then release **BOOT**. In Git Bash, from a project folder, run:

```bash
make program-dfu
```

If Windows does not detect the board for DFU upload, use the included `C:\dev\TheMagicKeys\daisy_seed\tools\zadig-2.9.exe`. In Zadig, enable **Options > List All Devices**, select **DFU in FS mode**, choose **WinUSB**, and replace the driver. Only do this if DFU upload is not detected; it changes the Windows USB driver for that interface.

## 6. Optional: debug with an ST-Link

Connect an ST-Link debug probe to the Daisy Seed. Install the VS Code **Cortex-Debug** extension, then use the project's Cortex Debug launch configuration. USB DFU programming does not require an ST-Link.

## Official setup references

- [Daisy C++ development environment](https://docs.daisy.audio/tutorials/cpp-dev-env/)
- [Windows toolchain installation](https://docs.daisy.audio/tutorials/toolchain-windows/)
- [Zadig driver setup](https://docs.daisy.audio/tutorials/zadig/)
