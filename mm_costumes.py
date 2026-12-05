"""Extract Majora's Mask child costumes using each pack's zzplayas metadata."""

import json
import re
import struct
import tempfile
import zlib
from pathlib import Path

MODELS = Path(__file__).resolve().parent / "models"
COSTUMES = MODELS / "costumes"
CATALOG = COSTUMES / "catalog.json"
RECORD = struct.Struct(">4sIII")

PACK_LABELS = {
    "Child_3DSMalon": "3DS Romani",
    "Child_ChibiRobo": "Chibi-Robo",
    "Child_Cool_Spot": "Cool Spot",
    "Child_CyberAceConnie": "Cyber Ace Connie",
    "Child_DiddyKong_Combined": "Diddy Kong",
    "Child_DonaldDuck": "Donald Duck",
    "Child_Falco": "Falco",
    "Child_FoxMcCloud": "Fox McCloud",
    "Child_Glover": "Glover",
    "Child_Medli": "Medli",
    "Child_Saria": "Saria",
    "Child_HatKid_Combined": "Hat Kid",
    "Child_JoeyWheeler": "Joey Wheeler",
    "Child_LinkElegyStatue": "Link Elegy Statue",
    "Child_LuigiLink": "Luigi Link",
    "Child_MetalSonic_Standard": "Metal Sonic",
    "Child_Neptune": "Young Neptune",
    "Child_Ninaninin_MM": "Nina",
    "Child_OOTZeldaN64_Combined": "N64 Zelda",
    "Child_SkullKid3DS": "3DS Skull Kid",
    "Child_ToonDarkMagicianGirl": "Toon Magician Girl",
    "Child_ToonLink_Combined": "Toon Link",
    "Child_billy": "Billy",
    "Crewmate": "Crewmate",
    "GoddessChildConnie": "Goddess Connie",
    "MMchild_FD": "Child Fierce Deity",
    "Mario64": "Mario 64",
    "TheRealSans": "Sans",
    "child_regressor_zelda_z64": "Regressor Zelda",
    "Combined_BlackGatomon_Combined": "Black Gatomon",
    "Combined_Chara_Combined": "Chara",
    "Combined_FoxLink": "Fox Link",
    "Combined_KristinV2_Combined": "Kristin V2",
    "Combined_KristinaV2_Combined": "Kristina V2",
    "Combined_Kristina_Olivine_Combined": "Kristina Olivine",
    "Combined_Machop_Machoke_Combined": "Machop",
    "Combined_Omori_Combined": "Omori",
    "Combined_Protogen_Combined": "Protogen",
    "Combined_Reimu": "Reimu",
    "Combined_Releasio_Link": "Releasio Link",
    "Combined_Tingle_Combined": "Tingle",
    "Waluigi": "Waluigi",
}


class Pak:
    def __init__(self, path: Path):
        self.data = path.read_bytes()
        if len(self.data) < 32 or not self.data.startswith(b"ModLoader64\0"):
            raise ValueError("invalid ModLoader64 header")
        table_end = RECORD.unpack_from(self.data, 16)[1]
        if not 32 <= table_end <= len(self.data) or table_end % RECORD.size:
            raise ValueError("invalid ModLoader64 table")
        records = list(RECORD.iter_unpack(self.data[16:table_end]))
        names_end = min(start for _, _, start, _ in records)
        self.entries = {}
        for codec, offset, start, end in records:
            if codec not in (b"DEFL", b"UNCO") or not table_end <= offset < names_end <= start < end <= len(self.data):
                raise ValueError("invalid ModLoader64 entry")
            delimiter = self.data.find(b"\xff", offset, names_end)
            name = self.data[offset:delimiter if delimiter != -1 else names_end].rstrip(b"\0").decode()
            self.entries[name] = (codec, start, end)

    def read(self, name: str) -> bytes:
        codec, start, end = self.entries[name]
        data = self.data[start:end]
        return zlib.decompress(data) if codec == b"DEFL" else data


def slug(text: str) -> str:
    return re.sub(r"[^a-z0-9]+", "-", text.lower()).strip("-")


def is_adult_variant(filename: str, label: str) -> bool:
    # Some packs place their adult-shaped MM mesh in the only MM slot.
    return bool(re.search(r"(?:^|[^a-z])(?:adult|mma)(?:$|[^a-z])", f"{filename} {label}".lower()))


def pack_models(path: Path):
    pak = Pak(path)
    metadata = next(name for name in pak.entries if name.endswith("/package.json"))
    definitions = json.loads(pak.read(metadata))["zzplayas"]
    mm = definitions.get("MM", definitions.get("MajorasMask", {}))
    models = mm["child_model"]
    if isinstance(models, str):
        models = [{"file": models}]
    folder = metadata.rsplit("/", 1)[0]
    pack_id = slug(path.stem)
    for index, model in enumerate(models):
        filename = model["file"]
        if not filename or (path.parent.name == "Combined" and is_adult_variant(filename, model.get("name", ""))):
            continue
        entry = f"{folder}/{filename}"
        data = pak.read(entry)
        if data[0x5000:0x500B] != b"MODLOADER64":
            raise ValueError(f"{entry} is not a zzplayas model")
        label = PACK_LABELS.get(path.stem, model.get("name") or path.stem)
        if index:
            label = model["name"].title()
        model_id = pack_id if not index else f"{pack_id}-{slug(model['file'].rsplit('/', 1)[-1][:-5])}"
        yield model_id, label, data


def write_if_changed(path: Path, data: bytes) -> None:
    if path.is_file() and path.read_bytes() == data:
        return
    with tempfile.NamedTemporaryFile(dir=path.parent, delete=False) as output:
        temporary = Path(output.name)
    try:
        temporary.write_bytes(data)
        temporary.replace(path)
    finally:
        temporary.unlink(missing_ok=True)


def refresh_costumes() -> None:
    COSTUMES.mkdir(parents=True, exist_ok=True)
    catalog = []
    for folder in ("Child", "Combined"):
        group = []
        for path in sorted((MODELS / folder).glob("*.pak")):
            try:
                for model_id, label, data in pack_models(path):
                    if len(catalog) + len(group) >= 252:
                        raise ValueError("costume catalog is full")
                    write_if_changed(COSTUMES / f"{model_id}.zobj", data)
                    group.append({"id": model_id, "name": label})
            except (ValueError, KeyError, StopIteration, zlib.error) as error:
                raise ValueError(f"Could not import {path.name}: {error}") from error
        # Existing child models keep their order and co-op indices.
        group.sort(key=lambda model: (model["name"].casefold(), model["id"]))
        catalog.extend(group)
    write_if_changed(CATALOG, (json.dumps(catalog, indent=2) + "\n").encode())


# These packs declare OoT replacements. Use their embedded part tables to
# assemble cosmetic MM weapons, with child geometry preferred when available.
EQUIPMENT_SOURCES = (
    ("claymore", "Claymore", "sword", "Equip_Claymore", "Claymore.zobj"),
    ("connie-wand", "Connie's Wand", "sword", "Equip_ConnieStaff", "Connie's Wand.zobj"),
    ("goddess-sword", "Goddess Sword", "sword", "Equip_GoddessSwords", "Goddess Sword.zobj"),
    ("goddess-biggoron", "Goddess Biggoron", "sword", "Equip_GoddessSwords", "Goddess Sword (Biggoron).zobj"),
    ("gram", "Gram", "sword", "Equip_Gram", "Gram.zobj"),
    ("mm3d-gilded", "MM3D Gilded Sword", "sword", "Equip_MM3D_Gilded_Sword", "MM3D Gilded Sword (Child).zobj"),
    ("soul-calibur", "Soul Calibur", "sword", "Equip_Soul_Calibur", "Soul Calibur.zobj"),
    ("umbrella", "Umbrella", "sword", "Equip_Umbrella", "Umbrella.zobj"),
    ("soul-calibur-shield", "Soul Calibur Shield", "shield", "Equip_Soul_Calibur", "Soul Calibur (Shield).zobj"),
    ("open-umbrella", "Open Umbrella", "shield", "Equip_Umbrella", "Open Umbrella.zobj"),
)


def equipment_parts(data: bytes, kind: str) -> list[int]:
    manifest = data.index(b"EQUIPMANIFEST")
    table = data.rindex(b"MODLOADER64", 0, manifest)
    count = struct.unpack_from(">I", data, table + 12)[0]
    if table + 16 + count * 8 > manifest:
        raise ValueError("equipment part table overlaps its manifest")
    definitions, _ = json.JSONDecoder().raw_decode(data[manifest + 16:].decode("ascii", errors="ignore"))
    oot = definitions["OOT"]
    labels = definitions["MM"]["human"] or oot["child"] or oot["adult"]
    parts = {}
    for index, label in labels.items():
        if not 0 <= int(index) < count:
            raise ValueError("invalid equipment part index")
        command, address = struct.unpack_from(">II", data, table + 16 + int(index) * 8)
        offset = address & 0xFFFFFF
        if command != 0xDE010000 or address >> 24 != 6 or not 0 < offset < table:
            raise ValueError("invalid equipment display list")
        parts[label.split("_", 1)[-1]] = offset
    return [parts["blade"], parts["hilt"]] if kind == "sword" else [parts["held"]]


def refresh_equipment() -> None:
    COSTUMES.mkdir(parents=True, exist_ok=True)
    equipment = []
    packs = {}
    for item_id, label, kind, archive, filename in EQUIPMENT_SOURCES:
        path = MODELS / "Equipment" / f"{archive}.pak"
        if not path.is_file():
            continue
        if archive not in packs:
            packs[archive] = Pak(path)
        pak = packs[archive]
        entry = next(name for name in pak.entries if name.rsplit("/", 1)[-1] == filename)
        data = pak.read(entry)
        offsets = equipment_parts(data, kind)
        write_if_changed(COSTUMES / f"equipment-{item_id}.zobj", data)
        equipment.append({"id": item_id, "name": label, "kind": kind, "offsets": offsets})
    write_if_changed(COSTUMES / "equipment.json", (json.dumps(equipment, indent=2) + "\n").encode())


if __name__ == "__main__":
    refresh_costumes()
    refresh_equipment()
