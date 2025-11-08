# Discord Updater

Discord updater is a simple C program meant for updaing discord when the current installed version is lower than the latest available one.

DISCLAIMER: This program is is intended for use on unix systems supporting the `.deb` software package format

## Dependencies

The following dependencies are required for this library:
```
make
libcurl
libsap
```

## Build Instructions

```console
$ git clone https://www.github.com/CG-Matt/discord-updater.git
$ cd discord-updater
$ make
```

The compiled program file can then be found inside of the build folder.

## Usage

Note: While not required, it's recommended that you do not autostart discord on system start when using this program.

To use the program simply add the compiled binary to your startup programs.

## Additional Configuration

Addictional configuration for the program such as temporary file paths and download URL is available in the `src/config.h` file.