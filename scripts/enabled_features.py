"""Collect the drivers selected by the firmware compiler in a disposable CI checkout."""

import json
import re
import sys
from pathlib import Path

SOURCE = Path("src/driver/drv_main.c")
WORKFLOW = Path(".github/workflows/workflow.yaml")
FEATURES = {
    "MQTT": "ENABLE_MQTT",
    "HA": "ENABLE_HA_DISCOVERY",
    "Tasmota": "ENABLE_TASMOTA_JSON",
    "DGR": "ENABLE_TASMOTADEVICEGROUPS",
    "NTP": "ENABLE_NTP",
    "LFS": "ENABLE_LITTLEFS",
    "Script": "ENABLE_OBK_SCRIPTING",
    "Berry": "ENABLE_OBK_BERRY",
    "BT Proxy": "ENABLE_BT_PROXY",
    "DHT": "ENABLE_DRIVER_DHT",
}


def instrument(source):
    # A pragma inside an initializer is invalid C. Mark each entry under its
    # original guards, then report all selections in one diagnostic after it.
    start = "static driver_t g_drivers[] = {"
    if source.count(start) != 1 or "OBK_CATALOGUE_" in source:
        raise ValueError("Expected one uninstrumented g_drivers table")
    before, table = source.split(start)
    table, after = table.split("\n};", 1)
    slots = []

    def mark(entry):
        key = f"OBK_CATALOGUE_{len(slots)}"
        slots.append(key)
        return f'#define {key} "{entry[1]},"\n{entry[0]}'

    # Refuse unfamiliar initializer forms instead of silently omitting drivers.
    code = re.sub(r"//[^\n]*", "", table)
    entry = r'^[ \t]*\{\s*"(\w+)"\s*,'
    marked = re.sub(entry, mark, table, flags=re.M)
    outside = re.sub(r"^[ \t]*#(?:if|ifdef|ifndef|elif|else|endif)\b.*$", "", code, flags=re.M)
    outside = re.sub(entry + r"[^{}]*\}[ \t]*,?", "", outside, flags=re.M)
    if not slots or outside.strip() or "/*" in code:
        raise ValueError("Unsupported driver initializer")

    report = []
    for key in slots:
        report.extend([f"#ifndef {key}", f'#define {key} ""', "#endif"])
    bits = []
    for flag in FEATURES.values():
        key = f"OBK_CATALOGUE_{flag}"
        bits.append(key)
        report.extend([f"#if {flag}", f'#define {key} "1"', "#else", f'#define {key} "0"', "#endif"])
    report.append(f'#pragma message("OBK_" "CATALOGUE[" {" ".join(slots)} "|" {" ".join(bits)} "]END")')
    # Restore source locations for subsequent code, including __LINE__.
    line = (before + table).count("\n") + 3
    report.append(f'#line {line}')
    return before + start + marked + "\n};\n" + "\n".join(report) + after


def parse_log(log):
    records = re.findall(r"OBK_CATALOGUE\[([^\r\n]*?\]END)", log)
    if len(records) != log.count("OBK_CATALOGUE[") or len(set(records)) != 1:
        raise ValueError("Missing or conflicting compiler records")
    match = re.fullmatch(r"((?:\w+,)+)\|([01]+)\]END", records[0])
    if not match or len(match[2]) != len(FEATURES):
        raise ValueError("Incomplete compiler record")
    drivers = match[1].rstrip(",").split(",")
    if len(set(map(str.lower, drivers))) != len(drivers):
        raise ValueError("Duplicate driver registration")
    return {"drivers": sorted(drivers, key=str.lower),
            "features": [name for name, bit in zip(FEATURES, match[2]) if bit == "1"]}


def builds():
    import yaml

    jobs = yaml.safe_load(WORKFLOW.read_text(encoding="utf-8"))["jobs"]
    keys = []
    for job in jobs.values():
        matrix = job.get("strategy", {}).get("matrix", {})
        if not matrix:
            continue
        if set(matrix) != {"include"} or not matrix["include"]:
            raise ValueError("Expected an explicit build matrix")
        for item in matrix["include"]:
            keys.append((item["platform"], item["variant"]))
    if not keys or len(set(keys)) != len(keys):
        raise ValueError("Missing or duplicate workflow builds")
    return keys


def collect(directory, platform, variant, log):
    row = parse_log(log)
    row.update(platform=platform, variant=variant)
    row["files"] = sorted(p.name for p in directory.iterdir() if p.is_file() and p.suffix != ".json")
    if not row["files"]:
        raise ValueError("No firmware output")
    (directory / f"catalogue-{platform}-{variant}.json").write_text(json.dumps(row), encoding="utf-8")


def load(directory, expected):
    rows = {}
    packaged = {p.name for p in directory.iterdir() if p.is_file()
                and not p.name.startswith(("catalogue-", "obkSimulator_")) and p.name != "enabledFeatures.md"}
    claimed = set()
    for path in directory.glob("catalogue-*.json"):
        row = json.loads(path.read_text(encoding="utf-8"))
        key = row["platform"], row["variant"]
        if key not in expected or key in rows:
            raise ValueError(f"Unexpected or duplicate manifest for {key}")
        row["files"] = sorted(packaged.intersection(row["files"]))
        if claimed.intersection(row["files"]):
            raise ValueError(f"Multiple builds claim the same firmware for {key}")
        claimed.update(row["files"])
        if not row["drivers"] or not row["files"]:
            raise ValueError(f"No matching packaged firmware for {key}")
        rows[key] = row
    missing = set(expected) - rows.keys()
    if missing:
        raise ValueError(f"Missing compiler manifests for {sorted(missing)}")
    if packaged - claimed:
        raise ValueError(f"Firmware without a compiler manifest: {sorted(packaged - claimed)}")
    return [rows[key] for key in expected]


def render(rows, version, commit):
    lines = ["# Enabled features and drivers", "",
             f"Build **{version}** · commit `{commit}` · {len(rows)} firmware builds", "",
             "Drivers are the `startDriver` names selected when compiling `g_drivers`. "
             "They may require configuration or hardware. DHT is a built-in capability.", "",
             "HA = Home Assistant discovery, DGR = Tasmota Device Groups, LFS = LittleFS.", "",
             "## Features", "", "| Platform | Variant | " + " | ".join(FEATURES) + " |",
             "|" + " --- |" * (2 + len(FEATURES))]
    for row in rows:
        cells = ["✓" if name in row["features"] else "–" for name in FEATURES]
        lines.append(f"| {row['platform']} | {row['variant']} | " + " | ".join(cells) + " |")
    lines.extend(["", "## Drivers by build", "", "| Platform | Variant | Drivers |", "| --- | --- | --- |"])
    index = {}
    for row in rows:
        platform, variant = row["platform"], row["variant"]
        lines.append(f"| {platform} | {variant} | {', '.join(row['drivers'])} |")
        for driver in row["drivers"]:
            index.setdefault(driver, []).append(f"{platform} ({variant})")
    lines.extend(["", "## Builds by driver", "", "| Driver | Builds |", "| --- | --- |"])
    for name in sorted(index, key=str.lower):
        lines.append(f"| {name} | {', '.join(index[name])} |")
    lines.extend(["", "## Packaged files", "", "| Platform | Variant | Files |", "| --- | --- | --- |"])
    for row in rows:
        files = "<br>".join(f"`{name}`" for name in row["files"])
        lines.append(f"| {row['platform']} | {row['variant']} | {files} |")
    return "\n".join(lines) + "\n"


if __name__ == "__main__":
    command, *args = sys.argv[1:]
    if command == "prepare":
        SOURCE.write_text(instrument(SOURCE.read_text(encoding="utf-8")), encoding="utf-8")
    elif command == "collect":
        directory, platform, variant, log = args
        collect(Path(directory), platform, variant, Path(log).read_text(encoding="utf-8", errors="replace"))
    elif command == "render":
        directory, version, commit = args
        result = render(load(Path(directory), builds()), version, commit)
        (Path(directory) / "enabledFeatures.md").write_text(result, encoding="utf-8")
    else:
        sys.exit("Expected prepare, collect or render")
