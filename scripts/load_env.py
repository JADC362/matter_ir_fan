# PlatformIO "pre" build script: turns every KEY=value line in the project's
# .env file into a compiler define named ENV_<KEY>, holding the value as a
# C string literal.
#
#   .env:        WIFI_SSID="My Network"
#   compiler:    -DENV_WIFI_SSID=\"My Network\"
#   C++:         const char* ssid = ENV_WIFI_SSID;   // "My Network"
#
# The ENV_ prefix keeps our macros from colliding with library macros
# (remember TIMEOUT_MS). Used from platformio.ini with:
#   extra_scripts = pre:scripts/load_env.py

import os

Import("env")  # noqa: F821  (injected by PlatformIO/SCons)

env_path = os.path.join(env.subst("$PROJECT_DIR"), ".env")

if not os.path.isfile(env_path):
    print("load_env.py: no .env file found. Copy .env.example to .env.")
    env.Exit(1)

defines = []
with open(env_path, encoding="utf-8") as f:
    for line_no, raw in enumerate(f, start=1):
        line = raw.strip()
        if not line or line.startswith("#"):
            continue
        if "=" not in line:
            print(f"load_env.py: .env line {line_no} has no '=', skipped")
            continue
        key, value = (part.strip() for part in line.split("=", 1))
        # Allow optional surrounding quotes: KEY="value" or KEY='value'.
        if len(value) >= 2 and value[0] == value[-1] and value[0] in "\"'":
            value = value[1:-1]
        # StringifyMacro adds the quotes and escapes special characters.
        defines.append(("ENV_" + key, env.StringifyMacro(value)))

env.Append(CPPDEFINES=defines)
print("load_env.py: loaded " + ", ".join(name for name, _ in defines))
