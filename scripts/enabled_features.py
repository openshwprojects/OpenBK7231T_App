"""Collect the drivers selected by the firmware compiler in a disposable CI checkout."""

import json
import re
import sys
from pathlib import Path

SOURCE = Path("src/driver/drv_main.c")
WORKFLOW = Path(".github/workflows/workflow.yaml")
DRIVER_DOCS = "https://github.com/openshwprojects/OpenBK7231T_App/blob/main/docs/drivers.md"
FEATURES = {
    "MQTT": "ENABLE_MQTT",
    "HA": "ENABLE_HA_DISCOVERY",
    "Tasmota JSON": "ENABLE_TASMOTA_JSON",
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


def read_build_log(platform, path):
    log = path.read_text(encoding="utf-8", errors="replace")
    # MT7687 build.sh redirects make's stderr and moves it after linking.
    if platform == "OpenMT7687":
        diagnostics = path.parent / "sdk/OpenMT7687/out/mt7687_hdk/openbeken/log/err.log"
        if diagnostics.is_file():
            log += "\n" + diagnostics.read_text(encoding="utf-8", errors="replace")
    return log


def collect(directory, platform, variant, log):
    row = parse_log(log)
    row.update(platform=platform, variant=variant)
    row["files"] = sorted(p.name for p in directory.iterdir() if p.is_file() and p.suffix != ".json")
    if not row["files"]:
        raise ValueError("No firmware output")
    (directory / f"catalogue-{platform}-{variant}.json").write_text(json.dumps(row), encoding="utf-8")


def load(directory, expected):
    rows = {}
    # Some artifacts retain their version/variant directory. Match only
    # siblings of each manifest, even if another build has the same basename.
    packaged = {p.relative_to(directory) for p in directory.rglob("*") if p.is_file()
                and not p.name.startswith(("catalogue-", "obkSimulator_")) and p.name != "enabledFeatures.md"}
    claimed = set()
    for path in directory.rglob("catalogue-*.json"):
        row = json.loads(path.read_text(encoding="utf-8"))
        key = row["platform"], row["variant"]
        if key not in expected or key in rows:
            raise ValueError(f"Unexpected or duplicate manifest for {key}")
        parent = path.parent.relative_to(directory)
        files = packaged.intersection(parent / name for name in row["files"] if Path(name).name == name)
        row["files"] = sorted(p.as_posix() for p in files)
        if claimed.intersection(files):
            raise ValueError(f"Multiple builds claim the same firmware for {key}")
        claimed.update(files)
        if not row["drivers"] or not row["files"]:
            raise ValueError(f"No matching packaged firmware for {key}")
        rows[key] = row
    missing = set(expected) - rows.keys()
    if missing:
        raise ValueError(f"Missing compiler manifests for {sorted(missing)}")
    if packaged - claimed:
        raise ValueError(f"Firmware without a compiler manifest: {sorted(packaged - claimed)}")
    return [rows[key] for key in expected]


def render_matrix(rows):
    # A feature such as NTP or DGR can also be a registered driver.
    common = set.intersection(*(set(row["features"]) - set(row["drivers"]) for row in rows))
    groups = {}
    for row in rows:
        drivers = tuple(row["drivers"])
        features = tuple(f for f in row["features"] if f not in common and f not in drivers)
        label = f"{row['platform']} ({row['variant']})"
        groups.setdefault((features, drivers), []).append(label)

    # Use absolute reference links so downloaded catalogues and job summaries work too.
    docs = Path("docs/drivers.md")
    text = docs.read_text(encoding="utf-8") if docs.is_file() else ""
    anchors = set(re.findall(r'<a name="driver-(\w+)">', text))
    linked = {name for row in rows for name in row["drivers"] if name.lower() in anchors}

    lines = []
    if common:
        lines.extend([f"**Included in every build** — {', '.join(sorted(common))}", ""])
    lines.extend(["HA = Home Assistant discovery, DGR = Tasmota Device Groups, LFS = LittleFS. "
                  "DHT is built in where listed.", "",
                  "| Build (variant) | Additional features | Drivers |", "| --- | --- | --- |"])
    for (features, drivers), labels in groups.items():
        names = ", ".join(f"[{name}]" if name in linked else name for name in drivers)
        lines.append(f"| {'<br>'.join(labels)} | {', '.join(features) or '–'} | {names} |")
    if linked:
        lines.append("")
        for name in sorted(linked, key=str.lower):
            lines.append(f"[{name}]: {DRIVER_DOCS}#driver-{name.lower()}")

    return "\n".join(lines)


def snapshot_matches(rows, guide):
    # Compare the visible capabilities of each build, independent of row grouping.
    start, end = "<!-- driver-matrix -->", "<!-- /driver-matrix -->"
    if guide.count(start) != 1 or guide.count(end) != 1:
        return False
    matrix, found, _ = guide.partition(start)[2].partition(end)
    if not found:
        return False

    def names(cell):
        return {" ".join(item.split()) for item in cell.split(",")}

    common = set()
    table = []
    # Reference definitions follow the table and do not describe build capabilities.
    matrix = re.sub(r"(?m)^[ \t]*\[\w+\]:[ \t]+\S+[ \t]*\r?$", "", matrix)
    for line in matrix.strip().splitlines():
        # Ignore inline code and emphasis without altering underscores in driver names.
        line = re.sub(r"(`+|\*+)(.+?)\1", r"\2", line.strip())
        if not table and "|" not in line:
            match = re.fullmatch(r"Included\s+in\s+every\s+build\s*[—:-]\s*(.+)", line)
            if match:
                if common:
                    return False
                common = names(match[1])
            continue
        line = line.removeprefix("|").removesuffix("|")
        cells = [" ".join(cell.split()) for cell in line.split("|")]
        if len(cells) != 3:
            return False
        table.append(cells)

    if len(table) < 3 or table[0] != ["Build (variant)", "Additional features", "Drivers"]:
        return False
    if not all(re.fullmatch(r":?-+:?", cell) for cell in table[1]):
        return False

    expected = {(row["platform"], row["variant"]): row for row in rows}
    for builds_cell, features_cell, drivers_cell in table[2:]:
        drivers = names(re.sub(r"\[(\w+)\]", r"\1", drivers_cell))
        features = common | (set() if features_cell in ("–", "-") else names(features_cell))
        for label in re.split(r"<br\s*/?>", builds_cell, flags=re.I):
            match = re.fullmatch(r"\s*([^\s()]+)\s*\(\s*([^\s()]+)\s*\)\s*", label)
            if not match:
                return False
            row = expected.pop(match.groups(), None)
            # NTP and DGR appear once, in the driver column, when registered.
            if row is None or drivers != set(row["drivers"]) or features != set(row["features"]) - drivers:
                return False
    return not expected


def render(rows, version, commit):
    lines = ["# Enabled features and drivers", "",
             f"Build **{version}** · commit `{commit}` · {len(rows)} firmware builds", "",
             "Search for a build or driver. Builds with identical support share a row. "
             "Drivers use their `startDriver` names and may require configuration or hardware.", ""]
    lines.append(render_matrix(rows))
    lines.extend(["", "<details>", "<summary>Firmware filenames by build</summary>", "",
                  "These files are in the combined CI artifact. GitHub Releases may publish only a subset.", "",
                  "| Platform | Variant | Files |", "| --- | --- | --- |"])
    for row in rows:
        files = "<br>".join(f"`{name}`" for name in row["files"])
        lines.append(f"| {row['platform']} | {row['variant']} | {files} |")
    lines.extend(["", "</details>"])
    return "\n".join(lines) + "\n"


if __name__ == "__main__":
    command, *args = sys.argv[1:]
    if command == "prepare":
        SOURCE.write_text(instrument(SOURCE.read_text(encoding="utf-8")), encoding="utf-8")
    elif command == "collect":
        directory, platform, variant, log = args
        collect(Path(directory), platform, variant, read_build_log(platform, Path(log)))
    elif command == "render":
        directory, version, commit = args
        rows = load(Path(directory), builds())
        result = render(rows, version, commit)
        (Path(directory) / "enabledFeatures.md").write_text(result, encoding="utf-8")
    elif command == "check-snapshot":
        guide = Path("docs/enabledFeatures.md")
        text = guide.read_text(encoding="utf-8") if guide.is_file() else ""
        if not snapshot_matches(load(Path(args[0]), builds()), text):
            print("### Driver documentation needs updating\n")
            print("Refresh the matrix in `docs/enabledFeatures.md` from this run's `enabledFeatures.md` "
                  "and update the snapshot link to this run.")
    else:
        sys.exit("Expected prepare, collect, render or check-snapshot")
