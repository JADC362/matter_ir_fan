# Turns each KEY=value line of .env into a C string define named ENV_<KEY>.

import os

Import("env")  # noqa: F821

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
        if len(value) >= 2 and value[0] == value[-1] and value[0] in "\"'":
            value = value[1:-1]
        defines.append(("ENV_" + key, env.StringifyMacro(value)))

env.Append(CPPDEFINES=defines)
print("load_env.py: loaded " + ", ".join(name for name, _ in defines))
