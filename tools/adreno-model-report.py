#!/usr/bin/env python3
# SPDX-FileCopyrightText: Copyright 2026 Amberlith contributors
# SPDX-License-Identifier: GPL-3.0-or-later
"""Summarise Amberlith's Android GPU bring-up report (Adreno & Mali) and emit a starter xspe defmodel.

    python3 tools/adreno-model-report.py REPORT [--vendor auto|adreno|mali] [--format summary|lisp|json] [-o OUT]
    python3 tools/gpu-model-report.py REPORT [--vendor auto|adreno|mali] [--format summary|lisp|json] [-o OUT]

Reads an Amberlith report.jsonl (or a logcat capture carrying amberlith JSON lines), collects
adreno.* and mali.* notes and suite verdicts, and writes either a human-readable summary followed
by a starter (defmodel ...) skeleton for xspe's src/isa/adreno/model/<gpu>.lisp or
src/isa/mali/model/<gpu>.lisp (default), the Lisp skeleton alone (--format lisp), or the parsed
facts as JSON (--format json).

Exit 0 when GPU probe data is present, 1 when the input holds no Adreno or Mali probe data, 2 on
I/O or usage error. Standard library only."""

import argparse
import json
import re
import sys

ADRENO_PREFIXES = (
    "adreno.device",
    "adreno.kgsl_calls",
    "adreno.kgsl",
    "adreno.vulkan",
    "adreno.ahb.summary",
    "adreno.ahb.probe",
    "adreno.ubwcvk",
)

MALI_PREFIXES = (
    "mali.device",
    "mali.kbase",
    "mali.vulkan",
    "mali.ahb.summary",
    "mali.ahb.probe",
)

MODEL_NUM_RE = re.compile(r"Adreno[^0-9]*([0-9]{3,4})", re.IGNORECASE)
MALI_MODEL_RE = re.compile(r"(?:Mali|Immortalis)[^A-Za-z0-9]*([GT][0-9]{2,4})", re.IGNORECASE)
JSON_START_RE = re.compile(r'\{.*"type"\s*:')


def parse_kv(payload):
    """Parses '; '-separated key=value pairs from an adreno.* or mali.* note payload."""
    fields = {}
    for part in payload.split(";"):
        part = part.strip()
        if "=" not in part:
            continue
        key, value = part.split("=", 1)
        fields[key.strip()] = value.strip()
    return fields


def parse_int(value):
    """Parses a decimal or 0x-prefixed integer, or returns None."""
    if value is None:
        return None
    text = str(value).strip()
    if not text or text in ("none", "unsupported", "untested"):
        return None
    try:
        return int(text, 0)
    except ValueError:
        return None


def iter_json_objects(text):
    """Yields parsed JSON objects from report.jsonl or logcat lines."""
    for raw in text.splitlines():
        line = raw.strip()
        if not line:
            continue
        if not line.startswith("{"):
            match = JSON_START_RE.search(line)
            if not match:
                continue
            line = line[match.start() :]
        try:
            obj = json.loads(line)
        except ValueError:
            continue
        if isinstance(obj, dict):
            yield obj


def parse_report(text):
    """Collects all adreno.* and mali.* notes and suite cases from a report or logcat text."""
    data = {
        "device": {},
        "kgsl": {},
        "vulkan": {},
        "ahb_summary": {},
        "ahb_probes": [],
        "ubwcvk": [],
        "kgsl_calls": {},
        "cases": [],
        "mali": {
            "device": {},
            "kbase": {},
            "vulkan": {},
            "ahb_summary": {},
            "ahb_probes": [],
            "cases": [],
        },
    }
    for obj in iter_json_objects(text):
        kind = obj.get("type")
        if kind == "note":
            note = obj.get("text", "")
            matched = False
            for prefix in ADRENO_PREFIXES:
                tag = prefix + ":"
                if note.startswith(tag):
                    kv = parse_kv(note[len(tag) :])
                    if prefix == "adreno.device":
                        data["device"] = kv
                    elif prefix == "adreno.kgsl":
                        data["kgsl"] = kv
                    elif prefix == "adreno.vulkan":
                        data["vulkan"] = kv
                    elif prefix == "adreno.ahb.summary":
                        data["ahb_summary"] = kv
                    elif prefix == "adreno.ahb.probe":
                        data["ahb_probes"].append(kv)
                    elif prefix == "adreno.ubwcvk":
                        data["ubwcvk"].append(kv)
                    elif prefix == "adreno.kgsl_calls":
                        data["kgsl_calls"] = kv
                    matched = True
                    break
            if not matched:
                for prefix in MALI_PREFIXES:
                    tag = prefix + ":"
                    if note.startswith(tag):
                        kv = parse_kv(note[len(tag) :])
                        mali = data["mali"]
                        if prefix == "mali.device":
                            mali["device"] = kv
                        elif prefix == "mali.kbase":
                            mali["kbase"] = kv
                        elif prefix == "mali.vulkan":
                            mali["vulkan"] = kv
                        elif prefix == "mali.ahb.summary":
                            mali["ahb_summary"] = kv
                        elif prefix == "mali.ahb.probe":
                            mali["ahb_probes"].append(kv)
                        break
        elif kind == "case" and obj.get("suite") in ("adreno", "mali"):
            entry = {
                "name": obj.get("name", ""),
                "tier": obj.get("tier", "none"),
                "result": obj.get("result", ""),
                "reason": obj.get("reason", ""),
                "detail": obj.get("detail", ""),
            }
            if obj.get("suite") == "adreno":
                data["cases"].append(entry)
            else:
                data["mali"]["cases"].append(entry)
    return data


def has_adreno_data(data):
    return bool(
        data["device"]
        or data["kgsl"]
        or data["vulkan"]
        or data["ahb_summary"]
        or data["ahb_probes"]
        or data["ubwcvk"]
        or data["kgsl_calls"]
        or data["cases"]
    )


def has_mali_data(data):
    mali = data.get("mali") or {}
    return bool(
        mali.get("device")
        or mali.get("kbase")
        or mali.get("vulkan")
        or mali.get("ahb_summary")
        or mali.get("ahb_probes")
        or mali.get("cases")
    )


def has_gpu_data(data):
    return has_adreno_data(data) or has_mali_data(data)


def detect_vendor(data):
    """Picks 'adreno' or 'mali' based on which GPU hardware responded in the report."""
    mali = data.get("mali") or {}
    adreno_active = bool(data["kgsl"]) or parse_int(data["vulkan"].get("vendor_id")) == 0x5143
    mali_active = (
        bool(mali.get("kbase"))
        or parse_int((mali.get("vulkan") or {}).get("vendor_id")) == 0x13B5
        or any(c.get("result") == "pass" for c in mali.get("cases") or [])
    )
    if mali_active and not adreno_active:
        return "mali"
    if adreno_active:
        return "adreno"
    if has_mali_data(data) and not has_adreno_data(data):
        return "mali"
    return "adreno"


def infer_model(data):
    """Derives xspe Adreno defmodel fields from collected probe facts."""
    dev = data["device"]
    kgsl = data["kgsl"]
    vk = data["vulkan"]
    ahb = data["ahb_summary"]
    calls = data["kgsl_calls"]

    chip_id = parse_int(kgsl.get("chip_id"))
    gpu_id = parse_int(kgsl.get("gpu_id"))
    gmem_size = parse_int(kgsl.get("gmem_size"))
    hbb = parse_int(kgsl.get("highest_bank_bit"))
    ubwc_mode = parse_int(kgsl.get("ubwc_mode"))
    cs_shared = parse_int(vk.get("cs_shared_mem"))

    model_num = None
    if gpu_id and gpu_id >= 200:
        model_num = str(gpu_id)
    else:
        for candidate in (kgsl.get("kgsl_model", ""), dev.get("sysfs_model", ""), vk.get("name", "")):
            match = MODEL_NUM_RE.search(candidate)
            if match:
                model_num = match.group(1)
                break

    if model_num:
        symbol = "a" + model_num
        chip = int(model_num[0]) if model_num[0].isdigit() else None
    elif chip_id is not None:
        core = (chip_id >> 24) & 0xFF
        chip = core if 5 <= core <= 9 else None
        symbol = "a%dxx" % chip if chip else "adreno_unknown"
    else:
        symbol = "adreno_unknown"
        chip = None

    isa_gen = chip * 100 if chip else None

    f16_preserve = parse_int(vk.get("f16_denorm_preserve"))
    f16_ftz = parse_int(vk.get("f16_denorm_ftz"))
    if f16_preserve == 1 and f16_ftz == 0:
        f16_denormals = ":keep"
    elif f16_ftz == 1 and f16_preserve == 0:
        f16_denormals = ":flush"
    elif chip is not None and f16_preserve == 1 and chip >= 8:
        f16_denormals = ":keep"
    elif chip is not None and f16_ftz == 1 and chip < 8:
        f16_denormals = ":flush"
    else:
        f16_denormals = None

    dp4_s = parse_int(vk.get("dp4a_signed"))
    dp4_u = parse_int(vk.get("dp4a_unsigned"))
    dp4_m = parse_int(vk.get("dp4a_mixed"))
    if dp4_s is not None and dp4_u is not None and dp4_m is not None:
        if dp4_s >= 0 and dp4_u >= 0 and dp4_m >= 0:
            dp4acc = bool(dp4_s and dp4_u and dp4_m)
        else:
            dp4acc = None
    else:
        dp4acc = None

    scanout_raw = ahb.get("scanout_ubwc")
    scanout_ubwc = True if scanout_raw == "true" else False if scanout_raw == "false" else None

    kgsl_calls = []
    sub_med = parse_int(calls.get("submit_median_ns"))
    sub_p99 = parse_int(calls.get("submit_p99_ns"))
    if sub_med is not None and sub_p99 is not None:
        kgsl_calls.append(("IOCTL_KGSL_GPU_COMMAND", sub_med, sub_p99))
    if parse_int(calls.get("fence_ok")) == 1:
        f_med = parse_int(calls.get("fence_median_ns"))
        f_p99 = parse_int(calls.get("fence_p99_ns"))
        if f_med is not None and f_p99 is not None:
            kgsl_calls.append(("IOCTL_KGSL_TIMESTAMP_EVENT", f_med, f_p99))
    w_med = parse_int(calls.get("wait_median_ns"))
    w_p99 = parse_int(calls.get("wait_p99_ns"))
    if w_med is not None and w_p99 is not None:
        kgsl_calls.append(("IOCTL_KGSL_DEVICE_WAITTIMESTAMP_CTXTID", w_med, w_p99))

    return {
        "vendor": "adreno",
        "symbol": symbol,
        "model_num": model_num,
        "chip": chip,
        "isa_gen": isa_gen,
        "gpu_id": gpu_id if (gpu_id and gpu_id > 0) else None,
        "chip_id": chip_id,
        "gmem_size": gmem_size if (gmem_size and gmem_size > 0) else None,
        "highest_bank_bit": hbb,
        "ubwc_mode": ubwc_mode,
        "cs_shared_mem_size": cs_shared if (cs_shared and cs_shared > 0) else None,
        "f16_denormals": f16_denormals,
        "dp4acc_compliant": dp4acc,
        "scanout_ubwc": scanout_ubwc,
        "kgsl_calls": kgsl_calls,
    }


def infer_mali_model(data):
    """Derives xspe Mali defmodel fields matching src/isa/mali/model/*.lisp."""
    mali = data.get("mali") or {}
    dev = mali.get("device") or {}
    kb = mali.get("kbase") or {}
    vk = mali.get("vulkan") or {}
    ahb = mali.get("ahb_summary") or {}

    product_id = parse_int(kb.get("product_id"))
    kbase_product = parse_int(kb.get("kbase_product"))
    raw_gpu_id = parse_int(kb.get("raw_gpu_id"))
    shader_cores = parse_int(kb.get("shader_cores"))
    l2_slices = parse_int(kb.get("l2_slices"))
    l2_cache_kb = parse_int(kb.get("l2_cache_kb"))
    cs_shared = parse_int(vk.get("cs_shared_mem"))
    subgroup_size = parse_int(vk.get("subgroup_size"))

    arch = None
    arch_minor = None
    product_major = None
    if product_id is not None and product_id > 0:
        arch = (product_id >> 12) & 0xF
        arch_minor = (product_id >> 8) & 0xF
        product_major = product_id & 0xF
        if kbase_product is None:
            kbase_product = product_id & 0xF00F
    else:
        arch_text = kb.get("arch", "")
        parts = arch_text.split(".")
        if len(parts) >= 2 and parts[0].isdigit() and parts[1].isdigit():
            arch = int(parts[0])
            arch_minor = int(parts[1])
        product_major = parse_int(kb.get("product_major"))

    frontend_raw = kb.get("frontend", "").lower()
    if frontend_raw in ("csf", "jm"):
        frontend = ":" + frontend_raw
    elif arch is not None:
        frontend = ":csf" if arch >= 10 else ":jm"
    else:
        frontend = None

    model_tag = None
    for candidate in (vk.get("name", ""), dev.get("gpuinfo", "")):
        match = MALI_MODEL_RE.search(candidate)
        if match:
            model_tag = match.group(1).lower()
            break

    if model_tag:
        symbol = model_tag
    elif kbase_product is not None and kbase_product > 0:
        symbol = "mali_%04x" % kbase_product
    else:
        symbol = "mali_unknown"

    scanout_raw = ahb.get("scanout_afbc")
    scanout_afbc = True if scanout_raw == "true" else False if scanout_raw == "false" else None

    return {
        "vendor": "mali",
        "symbol": symbol,
        "arch": arch,
        "arch_minor": arch_minor,
        "product_major": product_major,
        "product_id": product_id,
        "kbase_product": kbase_product,
        "raw_gpu_id": raw_gpu_id,
        "frontend": frontend,
        "shader_cores": shader_cores if (shader_cores and shader_cores > 0) else None,
        "l2_slices": l2_slices if (l2_slices and l2_slices > 0) else None,
        "l2_cache_kb": l2_cache_kb if (l2_cache_kb and l2_cache_kb > 0) else None,
        "cs_shared_mem_size": cs_shared if (cs_shared and cs_shared > 0) else None,
        "subgroup_size": subgroup_size if (subgroup_size and subgroup_size > 0) else None,
        "drm_mod_ext": parse_int(vk.get("drm_mod_ext")),
        "afbc_mods": parse_int(vk.get("afbc_mods")),
        "scanout_afbc": scanout_afbc,
    }


def render_lisp(data):
    """Emits a starter (defmodel ...) skeleton matching xspe's src/isa/adreno/model/*.lisp."""
    m = infer_model(data)
    dev = data["device"]
    kgsl = data["kgsl"]
    vk = data["vulkan"]

    gpu_label = vk.get("name") or kgsl.get("kgsl_model") or dev.get("sysfs_model") or m["symbol"]
    soc_label = dev.get("soc") if dev.get("soc") not in (None, "", "none") else dev.get("platform", "unknown")
    phone_label = " ".join(x for x in (dev.get("manufacturer", ""), dev.get("model", "")) if x and x != "none")
    if not phone_label:
        phone_label = "Android device"

    lines = [
        f";;;; {m['symbol']}.lisp - starter Adreno model from Amberlith Android bring-up report.",
        ";;;; SPDX-License-Identifier: GPL-3.0-or-later",
        ";;;;",
        f";;;; Collected on: {phone_label} (SoC {soc_label}, Android {dev.get('android', '?')} API {dev.get('sdk', '?')})",
    ]
    if m["highest_bank_bit"] is not None or m["ubwc_mode"] is not None:
        lines.append(
            ";;;; KGSL properties: highest_bank_bit=%s, ubwc_mode=%s, uche_gmem_vaddr=%s"
            % (
                m["highest_bank_bit"] if m["highest_bank_bit"] is not None else "unsupported",
                m["ubwc_mode"] if m["ubwc_mode"] is not None else "unsupported",
                kgsl.get("uche_gmem_vaddr", "unsupported"),
            )
        )
    lines.extend(
        [
            ";;;; TODO: fill static architecture fields (:num-ccu, :tile-align-w/h, :tile-max-w/h,",
            ";;;; :num-vsc-pipes, :wave-granularity, :fibers-per-sp) from Mesa's freedreno_devices.py",
            ";;;; and sysmem CCU offsets (:ccu-sysmem-color-offset, :ccu-sysmem-depth-offset) from a",
            ";;;; turnip .rd capture.",
            "",
            "(in-package :isa.adreno)",
            "",
            f"(defmodel {m['symbol']} :family adreno :isa adreno :role :gpu",
            f'  :doc "{gpu_label} ({soc_label})"',
        ]
    )

    id_parts = []
    if m["chip"] is not None:
        id_parts.append(f":chip {m['chip']}")
    if m["isa_gen"] is not None:
        id_parts.append(f":isa-gen {m['isa_gen']}")
    if m["gpu_id"] is not None:
        id_parts.append(f":gpu-id {m['gpu_id']}")
    if m["chip_id"] is not None:
        id_parts.append(f":chip-id #x{m['chip_id']:08X}")
    if id_parts:
        lines.append("  " + " ".join(id_parts))

    mem_parts = []
    if m["cs_shared_mem_size"] is not None:
        mem_parts.append(f":cs-shared-mem-size {m['cs_shared_mem_size']}")
    if m["gmem_size"] is not None:
        mem_parts.append(f":gmem-size {m['gmem_size']}")
    if mem_parts:
        lines.append("  " + " ".join(mem_parts))

    feat_parts = []
    if m["f16_denormals"] is not None:
        feat_parts.append(f":f16-denormals {m['f16_denormals']}")
    if m["dp4acc_compliant"] is not None:
        feat_parts.append(f":dp4acc-compliant {'t' if m['dp4acc_compliant'] else 'nil'}")
    if m["scanout_ubwc"] is not None:
        feat_parts.append(f":scanout-ubwc {'t' if m['scanout_ubwc'] else 'nil'}")
    if feat_parts:
        lines.append("  " + " ".join(feat_parts))

    if m["kgsl_calls"]:
        entries = " ".join(f'("{name}" {med} {p99})' for name, med, p99 in m["kgsl_calls"])
        lines.append("  ;; Amberlith adreno noop-IB KGSL ioctl latencies (median, p99 ns)")
        lines.append(f"  :kgsl-calls ({entries}))")
    else:
        lines[-1] = lines[-1] + ")"

    return "\n".join(lines) + "\n"


def render_mali_lisp(data):
    """Emits a starter (defmodel ...) skeleton matching xspe's src/isa/mali/model/*.lisp."""
    m = infer_mali_model(data)
    mali = data.get("mali") or {}
    dev = mali.get("device") or {}
    kb = mali.get("kbase") or {}
    vk = mali.get("vulkan") or {}

    gpu_label = vk.get("name") or dev.get("gpuinfo") or m["symbol"]
    soc_label = dev.get("soc") if dev.get("soc") not in (None, "", "none") else dev.get("platform", "unknown")
    phone_label = " ".join(x for x in (dev.get("manufacturer", ""), dev.get("model", "")) if x and x != "none")
    if not phone_label:
        phone_label = "Android device"

    lines = [
        f";;;; {m['symbol']}.lisp - starter Mali model from Amberlith Android bring-up report.",
        ";;;; SPDX-License-Identifier: GPL-3.0-or-later",
        ";;;;",
        f";;;; Collected on: {phone_label} (SoC {soc_label}, Android {dev.get('android', '?')} API {dev.get('sdk', '?')})",
    ]
    if kb:
        lines.append(
            f";;;; kbase: frontend={kb.get('frontend', '?')}, uk={kb.get('uk', '?')}, "
            f"product_id={kb.get('product_id', '?')}, shader_cores={kb.get('shader_cores', '?')}, "
            f"l2_slices={kb.get('l2_slices', '?')}, l2_cache_kb={kb.get('l2_cache_kb', '?')}"
        )
    if vk:
        lines.append(
            f";;;; Vulkan: {vk.get('name', '?')} (api={vk.get('api', '?')}, subgroup={vk.get('subgroup_size', '?')}, "
            f"cs_shared_mem={vk.get('cs_shared_mem', '?')}, drm_mod_ext={vk.get('drm_mod_ext', '?')}, "
            f"afbc_mods={vk.get('afbc_mods', '?')})"
        )
    lines.extend(
        [
            ";;;; TODO: fill static architecture fields (:variant, :tile-color-bytes, :tile-z-bytes,",
            ";;;; :rate-pixel, :rate-texel, :rate-varying, :rate-cvt, :rate-fma, :rate-sfu) from Mesa's",
            ";;;; src/panfrost/lib/pan_model.c.",
            "",
            "(in-package :isa.mali)",
            "",
            f"(defmodel {m['symbol']} :family mali :isa mali :role :gpu",
            f'  :doc "{gpu_label} ({soc_label})"',
        ]
    )

    id_parts = []
    if m["arch"] is not None:
        id_parts.append(f":arch {m['arch']}")
    if m["frontend"] is not None:
        id_parts.append(f":frontend {m['frontend']}")
    if m["arch_minor"] is not None:
        id_parts.append(f":arch-minor {m['arch_minor']}")
    if m["product_major"] is not None:
        id_parts.append(f":product-major {m['product_major']}")
        id_parts.append(f":product-majors ({m['product_major']})")
    if m["kbase_product"] is not None and m["kbase_product"] > 0:
        id_parts.append(f":kbase-product #x{m['kbase_product']:04X}")
    if id_parts:
        lines.append("  " + " ".join(id_parts) + ")")
    else:
        lines[-1] = lines[-1] + ")"

    return "\n".join(lines) + "\n"


def render_summary(data):
    """Emits a human-readable Adreno bring-up summary plus the starter defmodel skeleton."""
    dev = data["device"]
    kgsl = data["kgsl"]
    vk = data["vulkan"]
    ahb = data["ahb_summary"]
    calls = data["kgsl_calls"]
    m = infer_model(data)

    out = ["== Adreno Bring-Up Summary =="]
    if dev:
        out.append(
            f"Device: {dev.get('manufacturer', '?')} {dev.get('model', '?')} "
            f"(Android {dev.get('android', '?')} API {dev.get('sdk', '?')}, "
            f"platform={dev.get('platform', '?')}, soc={dev.get('soc', '?')})"
        )
        out.append(
            f"Sysfs:  model={dev.get('sysfs_model', '?')}, max_gpuclk={dev.get('max_gpuclk', '?')}"
        )
    if kgsl:
        out.append(
            f"KGSL:   chip_id={kgsl.get('chip_id', '?')} gpu_id={kgsl.get('gpu_id', '?')} "
            f"gmem={kgsl.get('gmem_size', '?')} bytes (base {kgsl.get('gmem_base', '?')}) "
            f"ubwc_mode={kgsl.get('ubwc_mode', '?')} highest_bank_bit={kgsl.get('highest_bank_bit', '?')} "
            f"uche_gmem_vaddr={kgsl.get('uche_gmem_vaddr', '?')} model={kgsl.get('kgsl_model', '?')}"
        )
    if vk:
        out.append(
            f"Vulkan: {vk.get('name', '?')} (vendor={vk.get('vendor_id', '?')}, "
            f"device={vk.get('device_id', '?')}, api={vk.get('api', '?')}, driver={vk.get('driver', '?')}, "
            f"ahb_ext={vk.get('ahb_ext', '?')}, cs_shared_mem={vk.get('cs_shared_mem', '?')}, "
            f"subgroup={vk.get('subgroup_size', '?')})"
        )
    if ahb:
        out.append(
            f"AHB:    scanout_ubwc={ahb.get('scanout_ubwc', '?')} "
            f"sc_720={ahb.get('sc_720_layout', '?')} (stride {ahb.get('sc_720_stride', '?')}) "
            f"v0_720={ahb.get('v0_720_layout', '?')} (stride {ahb.get('v0_720_stride', '?')}) "
            f"v0_ubwc_match={ahb.get('v0_ubwc_match', '?')} "
            f"magic={ahb.get('handle_magic', '?')} ubwc_bit_idx={ahb.get('ubwc_bit_idx', '?')} "
            f"cpu_linear={ahb.get('cpu_linear', '?')}"
        )
    for rec in data["ubwcvk"]:
        if "flag_size" in rec:
            out.append(
                f"UBWCVK: {rec.get('case', '?')} {rec.get('size', '?')} bytes={rec.get('bytes', '?')} "
                f"flag_size={rec.get('flag_size', '?')} color_off={rec.get('color_off', '?')} "
                f"color_pitch={rec.get('color_pitch', '?')} readback={rec.get('readback', '?')} "
                f"nz_flag={rec.get('nz_flag', '?')} nz_color={rec.get('nz_color', '?')} "
                f"nz_tail={rec.get('nz_tail', '?')}"
            )
        else:
            out.append(
                f"UBWCVK: {rec.get('case', '?')} {rec.get('size', '?')} bytes={rec.get('bytes', '?')} "
                f"stride={rec.get('stride', '?')} readback={rec.get('readback', '?')} "
                f"first_row_linear={rec.get('first_row_linear', '?')}"
            )
    if calls:
        out.append(
            f"KGSL timing ({calls.get('samples', '?')} samples): "
            f"alloc={calls.get('alloc_us', '?')} us, "
            f"submit={calls.get('submit_median_ns', '?')}/{calls.get('submit_p99_ns', '?')} ns (med/p99), "
            f"fence={calls.get('fence_median_ns', '?')}/{calls.get('fence_p99_ns', '?')} ns, "
            f"wait={calls.get('wait_median_ns', '?')}/{calls.get('wait_p99_ns', '?')} ns, "
            f"dmabuf_import={calls.get('dmabuf_import', '?')}"
        )
    if data["cases"]:
        out.append("")
        out.append("Cases:")
        for case in data["cases"]:
            extra = ""
            if case["result"] == "skip":
                extra = f" ({case['reason']}: {case['detail']})"
            elif case["result"] == "fail":
                extra = f" ({case['detail']})"
            out.append(f"  [{case['result'].upper():4s}] {case['name']}{extra}")

    out.append("")
    out.append(f"== Starter xspe defmodel ({m['symbol']}) ==")
    out.append(render_lisp(data).rstrip("\n"))
    return "\n".join(out) + "\n"


def render_mali_summary(data):
    """Emits a human-readable Mali bring-up summary plus the starter defmodel skeleton."""
    mali = data.get("mali") or {}
    dev = mali.get("device") or {}
    kb = mali.get("kbase") or {}
    vk = mali.get("vulkan") or {}
    ahb = mali.get("ahb_summary") or {}
    cases = mali.get("cases") or []
    m = infer_mali_model(data)

    out = ["== Mali Bring-Up Summary =="]
    if dev:
        out.append(
            f"Device: {dev.get('manufacturer', '?')} {dev.get('model', '?')} "
            f"(Android {dev.get('android', '?')} API {dev.get('sdk', '?')}, "
            f"platform={dev.get('platform', '?')}, soc={dev.get('soc', '?')})"
        )
        out.append(
            f"Sysfs:  dev_mali0={dev.get('dev_mali0', '?')}, gpuinfo={dev.get('gpuinfo', '?')}, "
            f"core_mask={dev.get('core_mask', '?')}, max_clock={dev.get('max_clock', '?')}"
        )
    if kb:
        out.append(
            f"kbase:  frontend={kb.get('frontend', '?')} uk={kb.get('uk', '?')} "
            f"product_id={kb.get('product_id', '?')} kbase_product={kb.get('kbase_product', '?')} "
            f"arch={kb.get('arch', '?')} rev={kb.get('rev', '?')} "
            f"cores={kb.get('shader_cores', '?')} (mask {kb.get('shader_present', '?')}) "
            f"l2={kb.get('l2_slices', '?')}x{kb.get('l2_cache_kb', '?')}KB"
        )
    if vk:
        out.append(
            f"Vulkan: {vk.get('name', '?')} (vendor={vk.get('vendor_id', '?')}, "
            f"device={vk.get('device_id', '?')}, api={vk.get('api', '?')}, driver={vk.get('driver', '?')}, "
            f"ahb_ext={vk.get('ahb_ext', '?')}, drm_mod_ext={vk.get('drm_mod_ext', '?')}, "
            f"afbc_mods={vk.get('afbc_mods', '?')}, cs_shared_mem={vk.get('cs_shared_mem', '?')}, "
            f"subgroup={vk.get('subgroup_size', '?')})"
        )
    if ahb:
        out.append(
            f"AHB:    scanout_afbc={ahb.get('scanout_afbc', '?')} "
            f"sc_720={ahb.get('sc_720_layout', '?')} (stride {ahb.get('sc_720_stride', '?')}, "
            f"bytes {ahb.get('sc_720_bytes', '?')}) sc_afbc={ahb.get('sc_afbc', '?')} "
            f"cpu_linear={ahb.get('cpu_linear', '?')}"
        )
    if cases:
        out.append("")
        out.append("Cases:")
        for case in cases:
            extra = ""
            if case["result"] == "skip":
                extra = f" ({case['reason']}: {case['detail']})"
            elif case["result"] == "fail":
                extra = f" ({case['detail']})"
            out.append(f"  [{case['result'].upper():4s}] {case['name']}{extra}")

    out.append("")
    out.append(f"== Starter xspe defmodel ({m['symbol']}) ==")
    out.append(render_mali_lisp(data).rstrip("\n"))
    return "\n".join(out) + "\n"


def main(argv=None):
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("report", help="Amberlith report.jsonl or logcat file")
    parser.add_argument(
        "--vendor",
        choices=("auto", "adreno", "mali"),
        default="auto",
        help="GPU vendor section to render (default: auto)",
    )
    parser.add_argument(
        "--format",
        choices=("summary", "lisp", "json"),
        default="summary",
        help="output format (default: summary)",
    )
    parser.add_argument("-o", "--out", help="output file (standard output when omitted)")
    args = parser.parse_args(argv)

    try:
        with open(args.report, "rb") as f:
            text = f.read().decode("utf-8", "replace")
    except OSError as err:
        print(f"gpu-model-report: {err}", file=sys.stderr)
        return 2

    data = parse_report(text)
    if not has_gpu_data(data):
        print(f"gpu-model-report: no Adreno or Mali bring-up data found in {args.report}", file=sys.stderr)
        return 1

    vendor = detect_vendor(data) if args.vendor == "auto" else args.vendor
    if vendor == "mali" and not has_mali_data(data):
        print(f"gpu-model-report: no Mali bring-up data found in {args.report}", file=sys.stderr)
        return 1
    if vendor == "adreno" and not has_adreno_data(data):
        print(f"gpu-model-report: no Adreno bring-up data found in {args.report}", file=sys.stderr)
        return 1

    if args.format == "lisp":
        rendered = render_mali_lisp(data) if vendor == "mali" else render_lisp(data)
    elif args.format == "json":
        model = infer_mali_model(data) if vendor == "mali" else infer_model(data)
        payload = {"vendor": vendor, "facts": data, "model": model}
        rendered = json.dumps(payload, indent=2, sort_keys=True) + "\n"
    else:
        rendered = render_mali_summary(data) if vendor == "mali" else render_summary(data)

    if args.out:
        try:
            with open(args.out, "w", encoding="utf-8") as sink:
                sink.write(rendered)
        except OSError as err:
            print(f"gpu-model-report: {err}", file=sys.stderr)
            return 2
    else:
        sys.stdout.write(rendered)
    return 0


if __name__ == "__main__":
    sys.exit(main())
