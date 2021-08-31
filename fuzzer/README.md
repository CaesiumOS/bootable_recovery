# Fuzzer for recovery

## Plugin Design Considerations
The fuzzer plugin for `recovery` is designed based on the understanding of the
source code and tries to achieve the following:

##### Maximize code coverage
The configuration parameters are not hardcoded, but instead selected based on
incoming data. This ensures more code paths are reached by the fuzzer.

| Parameter| Valid Values| Configured Value|
|------------- |-------------| ----- |
| String arguments | 0. `DEFAULT_LOCALE` 1. `/data/local/tmp` 2. `update_in_progress` 3. `reboot`  4. Any string with maximum length 256  | Value obtained from FuzzedDataProvider |
| Byte arguments | Any value of type `uint8_t` | Value obtained from FuzzedDataProvider |
| Return value of IsTextVisible() |  0.`true` 1.`false`  | Value obtained from FuzzedDataProvider |
| Return value of WasTextEverVisible() |  0.`true` 1.`false`  | Value obtained from FuzzedDataProvider |
| Return value of ShowMenuFuzzedVal() | 0.`RecoveryUI::KeyError::INTERRUPTED` 1.`RecoveryUI::KeyError::TIMED_OUT` 2. Any number between `0` and `13`| Value obtained from FuzzedDataProvider |

This also ensures that the plugin is always deterministic for any given input.

##### Maximize utilization of input data
The plugin feed the entire input data to the module.
This ensures that the plugins tolerates any kind of input (empty, huge,
malformed, etc) and doesn't `exit()` on any input and thereby increasing the
chance of identifying vulnerabilities.

## Build

This describes steps to build recovery_fuzzer binary.

### Android

#### Steps to build
Build the fuzzer
```
  $ mm -j$(nproc) recovery_fuzzer
```
### Steps to run

To run on device
```
  $ adb sync data
  $ adb shell /data/fuzz/arm64/recovery_fuzzer/recovery_fuzzer
```

## References:
 * http://llvm.org/docs/LibFuzzer.html
 * https://github.com/google/oss-fuzz
