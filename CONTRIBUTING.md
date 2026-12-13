## If you are reporting bugs

1. Check that you are using the latest version. To build the latest AutoWifi, look at README.md.
2. Check the open issues to make sure your bug is not already reported and closed issues if it reported and fixed. Don't send a bug if it's already been reported.
3. Reproduce the bug and post the service log, see Troubleshooting in README.md.
4. Describe the steps to reproduce the bug.
5. Describe which device and Sailfish OS version you are using.
6. Attach a screenshot if it will help clarify the situation.

## If you are contributing code

### Which branch?

* We recommend using the `master` branch.

### Third-party libraries

* The philosophy of any Xash Project by Uncle Mike: don't be bloated. We follow it too.
* Adding new libraries are allowed only if there is a REAL reason to use it. It will be nice, if you leave a possibility to remove the new dependency at build-time.
* Adding new dependencies for the Waf Build System is not welcomed.

### Portability level

* The target is Sailfish OS: the code must build with Qt 5.6 and the compiler that comes with the system, on the device itself.
* The Qt 6 build exists to run the service and its tests on a desktop. Keep it working, but don't use anything Qt 5.6 doesn't have.
* The service runs all the time. It must not wake the device up or poll anything while the hotspot is off.

### Code style

* This project uses the code style convention of Xash3D FWGS, a mix of Quake's and HLSDK's C/C++ one. If you are unsure, mimic the code around your change.
* Formatting:
  * Tabs for indentation. Spaces for alignment after the first token.
  * Spaces inside parentheses, but not between consecutive ones: `if( !name.startsWith( prefix ))`.
  * Every brace on its own line. QML is the exception, it follows the Qt convention.
  * A single statement body may go without braces, but on its own line, never `if( x ) return;`.
  * Don't wrap long lines to fit 80 columns, keep a `qWarning( ... )` call on one line.
* Code:
  * Declare variables at first use, `for( int i = 0; ... )` is fine. Don't open a `{ }` block just to hold a declaration.
  * Order static functions so they are defined before use, instead of adding a forward declaration.
  * Index arrays explicitly (`d[i*4+0]`) instead of advancing a pointer in the `for()` header.
  * Test `HAVE_*` macros from the build system with `#if`, not `#ifdef`.
  * Mark helpers that only some configurations use with `Q_DECL_UNUSED` instead of wrapping them in `#if`.
  * Prefer what Qt already has over rolling your own.
  * Avoid magic numbers.
  * While macros are powerful, it's better to avoid overusing them.
* Comments:
  * Don't restate what the code already says, comment only a non-obvious reason.
  * The explanation of a bug fix goes into the commit message, not into a comment.
  * Function banners have the name, a blank line, and, rarely, a description of a non-obvious contract:
    ```cpp
    /*
    ========================
    BootTime

    unlike the monotonic clock, keeps counting while the device is suspended
    ========================
    */
    ```
* **ANY** commit message should start from declaring  tags, in the format:
  
  `tag: added some bugs`
  
  `tag: subtag: fixed some features`
  
  The tags can be a:
  * subsystem
  * simple feature name or even just a filename, without the extension.
  Just always keep them the same because it helps keep the commit history clean and messages short.

### Error handling

* Don't use `assert()`, `Q_ASSERT()` or similar macros. They make the same input behave differently depending on the build type.
* For every check, ask what happens when the condition is false:
  * If it can't be false, because the caller guarantees it or the pointer was already dereferenced a line above, don't check.
  * If it can, because the value comes from D-Bus, the settings file, sysfs or the user, check it at runtime in every build and recover: print an error and skip the work, return, or use a safe value.
* Report errors with `qWarning()`. Keep the paths that run on every timer tick quiet, they would flood the journal.
* When there isn't enough information to decide, leave the hotspot on.

## LLM-based tools usage.

While we wouldn't recommend using any LLM-based (also misleadingly called AI) tools, we understand that they are here to stay.

Whether you're reporting a bug or contributing to the code, you will take complete authorship and responsibility over the provided content, and the same rules will apply to you as for everybody else, so validate the bug report or the patch it before sending it.
