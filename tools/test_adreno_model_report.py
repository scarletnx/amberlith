# SPDX-FileCopyrightText: Copyright 2026 Amberlith contributors
# SPDX-License-Identifier: GPL-3.0-or-later
"""Unit tests for tools/adreno-model-report.py using synthetic Android JSONL and logcat fixtures."""

import contextlib
import importlib.util
import io
import json
import os
import tempfile
import unittest

HERE = os.path.dirname(os.path.abspath(__file__))
SPEC = importlib.util.spec_from_file_location("adreno_model_report", os.path.join(HERE, "adreno-model-report.py"))
tool = importlib.util.module_from_spec(SPEC)
SPEC.loader.exec_module(tool)


def note(text):
    return json.dumps({"type": "note", "text": text})


def case_line(name, result="pass", tier="none", reason=None, detail="", suite="adreno"):
    obj = {"type": "case", "suite": suite, "name": name, "tier": tier, "result": result, "detail": detail}
    if reason is not None:
        obj["reason"] = reason
    return json.dumps(obj)


A610_REPORT = "\n".join(
    [
        note("Amberlith 1.32.0 (fixture) starting"),
        note(
            "adreno.device: manufacturer=Xiaomi; model=M2010J19CG; platform=bengal; soc=SM6115; "
            "hardware=qcom; android=17; sdk=36; sysfs_model=Adreno610v1; max_gpuclk=950000000; "
            "freqs=950000000 700000000 465000000"
        ),
        note(
            "adreno.kgsl: open=rw; chip_id=0x06010000; gpu_id=610; device_id=0; mmu=1; "
            "gmem_base=0x100000; gmem_size=135168; ubwc_mode=2; highest_bank_bit=14; "
            "uche_gmem_vaddr=0x100000; bitness=48; min_access=32; vk_device_id=0x06010000; "
            "va64_size=0x10000000000; kgsl_ver=3.14/1.0; kgsl_model=Adreno610v1"
        ),
        case_line("device properties and KGSL identity report chip_id and GMEM"),
        note(
            "adreno.vulkan: vendor_id=0x5143; device_id=0x06010000; device_type=1; api=1.1.128; "
            "driver=0x801f6000; name=Adreno (TM) 610; ahb_ext=1; foreign_ext=1; ext_mem=1; "
            "ycbcr=1; ded_alloc=1; mem_req2=1; drm_mod_ext=0; cs_shared_mem=16384; "
            "max_img_2d=16384; subgroup_size=64; f16_denorm_preserve=0; f16_denorm_ftz=1; "
            "dp4a_signed=0; dp4a_unsigned=0; dp4a_mixed=0"
        ),
        case_line("Vulkan physical device properties and AHB extensions"),
        note(
            "adreno.ahb.probe: usage=android_sc; fmt=RGBA8; size=1280x720; stride=1280; "
            "bytes=3686400; nfds=1; nints=16; ints=676d736d,00000000,00000001,00000000; "
            "ubwc_bit=0; layout=linear_tight; ubwc_flag_size=20480; ubwc_pitch=5120; ubwc_total=3706880"
        ),
        note(
            "adreno.ahb.probe: usage=android_sc+vendor0; fmt=RGBA8; size=1280x720; stride=1280; "
            "bytes=3706880; nfds=1; nints=16; ints=676d736d,08000000,00000001,00000000; "
            "ubwc_bit=1; layout=ubwc_match; ubwc_flag_size=20480; ubwc_pitch=5120; ubwc_total=3706880"
        ),
        note(
            "adreno.ahb.summary: scanout_ubwc=true; sc_720_layout=linear_tight; sc_720_stride=1280; "
            "v0_720_layout=ubwc_match; v0_720_stride=1280; sc_ubwc=0/9; v0_ubwc_match=9/9; "
            "handle_magic=0x676d736d; ubwc_bit_idx=1; cpu_linear=linear_verified"
        ),
        case_line("AHardwareBuffer gralloc scanout and UBWC layout match ubwc.lisp"),
        note(
            "adreno.ubwcvk: case=ubwc_random; size=1280x720; bytes=3706880; layout_total=3706880; "
            "stride=1280; alloc_size=3706880; mem_bits=0x1; readback=ok; flag_off=0; flag_pitch=128; "
            "flag_size=20480; color_off=20480; color_pitch=5120; nz_flag=14400/23040; nz_flag_pad=0; "
            "nz_color=3672000/3686400; nz_color_pad=0; nz_tail=0"
        ),
        note(
            "adreno.ubwcvk: case=ubwc_solid; size=1280x720; bytes=3706880; layout_total=3706880; "
            "stride=1280; alloc_size=3706880; mem_bits=0x1; readback=ok; flag_off=0; flag_pitch=128; "
            "flag_size=20480; color_off=20480; color_pitch=5120; nz_flag=14400/23040; nz_flag_pad=0; "
            "nz_color=0/3686400; nz_color_pad=0; nz_tail=0"
        ),
        note(
            "adreno.ubwcvk: case=linear_random; size=1280x720; bytes=3686400; stride=1280; "
            "alloc_size=3686400; mem_bits=0x1; vk_linear_pitch=5120; vk_linear_size=3686400; "
            "readback=ok; nz_rows=3672000/3686400; nz_tail=0; first_row_linear=yes"
        ),
        case_line("Vulkan AHB import round-trips pixels and maps UBWC flag and colour planes", tier="exact"),
        note(
            "adreno.kgsl_calls: samples=32; alloc_ns=120000; alloc_us=120; "
            "submit_median_ns=386459; submit_p99_ns=1128385; submit_us=386; fence_ok=1; "
            "fence_median_ns=109323; fence_p99_ns=431250; wait_median_ns=83542; "
            "wait_p99_ns=338958; wait_us=83; dmabuf_import=ok(va=0x200000000,size=16384)"
        ),
        case_line("KGSL context, noop submit, fence and wait latencies"),
        json.dumps({"type": "summary", "passed": 5, "failed": 0, "skipped": 0, "crashed": 0}),
    ]
)

A830_REPORT = "\n".join(
    [
        note(
            "adreno.device: manufacturer=Xiaomi; model=POCO F8 Pro; platform=sun; soc=SM8750; "
            "hardware=qcom; android=16; sdk=36; sysfs_model=unreadable(errno=13); max_gpuclk=unreadable(errno=13); "
            "freqs=unreadable(errno=13)"
        ),
        note(
            "adreno.kgsl: open=rw; chip_id=0x44050001; gpu_id=0; device_id=0; mmu=1; "
            "gmem_base=0x100000; gmem_size=12582912; ubwc_mode=5; highest_bank_bit=16; "
            "uche_gmem_vaddr=0x100000; bitness=48; min_access=64; vk_device_id=0x44050001; "
            "va64_size=0x10000000000; kgsl_ver=3.14/1.0; kgsl_model=Adreno830v2"
        ),
        note(
            "adreno.vulkan: vendor_id=0x5143; device_id=0x44050001; device_type=1; api=1.4.303; "
            "driver=0x80300000; name=Adreno (TM) 830; ahb_ext=1; foreign_ext=1; ext_mem=1; "
            "ycbcr=1; ded_alloc=1; mem_req2=1; drm_mod_ext=0; cs_shared_mem=32768; "
            "max_img_2d=16384; subgroup_size=128; f16_denorm_preserve=1; f16_denorm_ftz=0; "
            "dp4a_signed=1; dp4a_unsigned=1; dp4a_mixed=1"
        ),
        note(
            "adreno.ahb.summary: scanout_ubwc=true; sc_720_layout=linear_align32; sc_720_stride=1280; "
            "v0_720_layout=ubwc_match; v0_720_stride=1280; sc_ubwc=0/9; v0_ubwc_match=9/9; "
            "handle_magic=0x00000000; ubwc_bit_idx=2; cpu_linear=linear_verified"
        ),
        note(
            "adreno.kgsl_calls: samples=32; alloc_ns=45000; alloc_us=45; "
            "submit_median_ns=35313; submit_p99_ns=123282; submit_us=35; fence_ok=1; "
            "fence_median_ns=10000; fence_p99_ns=50729; wait_median_ns=23750; "
            "wait_p99_ns=123333; wait_us=23; dmabuf_import=ok(va=0x200100000,size=16384)"
        ),
    ]
)

NON_ADRENO_REPORT = "\n".join(
    [
        note(
            "adreno.device: manufacturer=Google; model=sdk_gphone64_x86_64; platform=ranchu; soc=none; "
            "hardware=ranchu; android=16; sdk=36; sysfs_model=unreadable(errno=2); "
            "max_gpuclk=unreadable(errno=2); freqs=unreadable(errno=2)"
        ),
        case_line(
            "device properties and KGSL identity report chip_id and GMEM",
            result="skip",
            reason="unavailable",
            detail="cannot open /dev/kgsl-3d0: No such file or directory (errno 2)",
        ),
        case_line(
            "Vulkan AHB import round-trips pixels and maps UBWC flag and colour planes",
            result="skip",
            reason="unavailable",
            detail="Vulkan physical device is not Qualcomm Adreno (vendor 0x1ae0)",
        ),
    ]
)

MALI_G615_REPORT = "\n".join(
    [
        note("Amberlith 1.32.0 (fixture) starting"),
        note(
            "mali.device: manufacturer=Xiaomi; model=2311DRK48G; platform=mt6897; soc=MT6897; "
            "hardware=mt6897; android=15; sdk=35; dev_mali0=rw; gpuinfo=Mali-G615 6 cores 0xb803; "
            "core_mask=0x3f; max_clock=1400000000; freqs=1400000000 1000000000 500000000"
        ),
        case_line("device properties and Mali sysfs identity", suite="mali"),
        note(
            "mali.kbase: open=rw; frontend=csf; uk=1.20; props=42; product_id=0xb803; kbase_product=0xb003; "
            "raw_gpu_id=0xb8030000; arch=11.8.0; product_major=3; rev=r0p0; shader_present=0x3f; "
            "shader_cores=6; l2_present=0x3; l2_slices=2; l2_cache_kb=512; tiler_present=0x1; "
            "max_threads=1024; max_workgroup=1024; max_registers=65536; freq_khz_max=1400000; "
            "core_features=0x0; mem_features=0x1; mmu_features=0x2830; gpu_features=0x0; "
            "csf_glb_ver=0x10000; csf_groups=2; csf_streams=8"
        ),
        case_line("/dev/mali0 kbase version check and GPU properties", suite="mali"),
        note(
            "mali.vulkan: vendor_id=0x13b5; device_id=0xb8030000; device_type=1; api=1.3.264; "
            "driver=0x2c000000; name=Mali-G615 MC6; ahb_ext=1; foreign_ext=1; ext_mem=1; "
            "ycbcr=1; ded_alloc=1; mem_req2=1; drm_mod_ext=1; drm_mods=6; afbc_mods=4; f16_int8=1; "
            "cs_shared_mem=32768; max_img_2d=16384; max_wg_inv=1024; subgroup_size=16; "
            "f16_denorm_preserve=1; f16_denorm_ftz=0; dp4a_signed=1; dp4a_unsigned=1; dp4a_mixed=1"
        ),
        case_line("Vulkan physical device properties, AHB and DRM format modifiers", suite="mali"),
        note(
            "mali.ahb.summary: scanout_afbc=true; sc_720_layout=afbc_16x16_match; sc_720_stride=1280; "
            "sc_720_bytes=3747840; sc_afbc=4/4; cpu_linear=linear_verified"
        ),
        case_line("AHardwareBuffer gralloc scanout and AFBC layout", suite="mali"),
    ]
)

MALI_G57_JM_REPORT = "\n".join(
    [
        note(
            "mali.device: manufacturer=Generic; model=G57Phone; platform=mt6833; soc=MT6833; "
            "hardware=mt6833; android=14; sdk=34; dev_mali0=rw; gpuinfo=Mali-G57 2 cores 0x9091; "
            "core_mask=0x3; max_clock=950000000; freqs=950000000"
        ),
        note(
            "mali.kbase: open=rw; frontend=jm; uk=11.36; props=30; product_id=0x9091; kbase_product=0x9001; "
            "raw_gpu_id=0x90910000; arch=9.0.9; product_major=1; rev=r0p0; shader_present=0x3; "
            "shader_cores=2; l2_present=0x1; l2_slices=1; l2_cache_kb=256"
        ),
        note(
            "mali.vulkan: vendor_id=0x13b5; device_id=0x90910000; device_type=1; api=1.1.198; "
            "driver=0x26000000; name=Mali-G57 MC2; ahb_ext=1; drm_mod_ext=0; afbc_mods=0; "
            "cs_shared_mem=32768; subgroup_size=16"
        ),
    ]
)


class AdrenoModelReportTest(unittest.TestCase):
    def test_a610_defmodel_matches_xspe_conventions(self):
        data = tool.parse_report(A610_REPORT)
        model = tool.infer_model(data)
        self.assertEqual(model["symbol"], "a610")
        self.assertEqual(model["chip"], 6)
        self.assertEqual(model["isa_gen"], 600)
        self.assertEqual(model["gpu_id"], 610)
        self.assertEqual(model["chip_id"], 0x06010000)
        self.assertEqual(model["gmem_size"], 135168)
        self.assertEqual(model["cs_shared_mem_size"], 16384)
        self.assertEqual(model["f16_denormals"], ":flush")
        self.assertFalse(model["dp4acc_compliant"])
        self.assertTrue(model["scanout_ubwc"])
        self.assertEqual(len(model["kgsl_calls"]), 3)

        lisp = tool.render_lisp(data)
        self.assertIn("(defmodel a610 :family adreno :isa adreno :role :gpu", lisp)
        self.assertIn(":chip 6 :isa-gen 600 :gpu-id 610 :chip-id #x06010000", lisp)
        self.assertIn(":cs-shared-mem-size 16384 :gmem-size 135168", lisp)
        self.assertIn(":f16-denormals :flush :dp4acc-compliant nil :scanout-ubwc t", lisp)
        self.assertIn('("IOCTL_KGSL_GPU_COMMAND" 386459 1128385)', lisp)
        self.assertIn('("IOCTL_KGSL_TIMESTAMP_EVENT" 109323 431250)', lisp)
        self.assertIn('("IOCTL_KGSL_DEVICE_WAITTIMESTAMP_CTXTID" 83542 338958)', lisp)

    def test_a830_derives_chip_8_from_model_name_when_gpu_id_is_zero(self):
        data = tool.parse_report(A830_REPORT)
        model = tool.infer_model(data)
        self.assertEqual(model["symbol"], "a830")
        self.assertEqual(model["chip"], 8)
        self.assertEqual(model["isa_gen"], 800)
        self.assertIsNone(model["gpu_id"])
        self.assertEqual(model["chip_id"], 0x44050001)
        self.assertEqual(model["f16_denormals"], ":keep")
        self.assertTrue(model["dp4acc_compliant"])
        self.assertTrue(model["scanout_ubwc"])

        lisp = tool.render_lisp(data)
        self.assertIn("(defmodel a830 :family adreno :isa adreno :role :gpu", lisp)
        self.assertIn(":chip 8 :isa-gen 800 :chip-id #x44050001", lisp)
        self.assertNotIn(":gpu-id", lisp)
        self.assertIn(":f16-denormals :keep :dp4acc-compliant t :scanout-ubwc t", lisp)

    def test_non_adreno_skips_render_cleanly(self):
        data = tool.parse_report(NON_ADRENO_REPORT)
        self.assertTrue(tool.has_adreno_data(data))
        summary = tool.render_summary(data)
        self.assertIn("sdk_gphone64_x86_64", summary)
        self.assertIn("[SKIP]", summary)
        self.assertIn("cannot open /dev/kgsl-3d0", summary)

    def test_logcat_prefixed_lines_parse(self):
        logcat = "\n".join(
            f"12-11 20:00:00.000  1234  1235 I amberlith: {line}" for line in A610_REPORT.splitlines()
        )
        data = tool.parse_report(logcat)
        self.assertEqual(tool.infer_model(data)["symbol"], "a610")
        self.assertEqual(len(data["cases"]), 5)
        self.assertEqual(len(data["ubwcvk"]), 3)

    def test_cli_formats_and_exit_codes(self):
        with tempfile.TemporaryDirectory() as td:
            p_a610 = os.path.join(td, "a610.jsonl")
            p_empty = os.path.join(td, "empty.jsonl")
            p_out = os.path.join(td, "a610.lisp")
            with open(p_a610, "w", encoding="utf-8") as f:
                f.write(A610_REPORT)
            with open(p_empty, "w", encoding="utf-8") as f:
                f.write('{"type":"summary","passed":0,"failed":0,"skipped":0,"crashed":0}\n')

            out, err = io.StringIO(), io.StringIO()
            with contextlib.redirect_stdout(out), contextlib.redirect_stderr(err):
                self.assertEqual(tool.main([p_a610, "--format", "json"]), 0)
                parsed = json.loads(out.getvalue())
                self.assertEqual(parsed["model"]["symbol"], "a610")
                self.assertEqual(tool.main([p_a610, "--format", "lisp", "-o", p_out]), 0)
                self.assertEqual(tool.main([p_empty]), 1)
                self.assertEqual(tool.main([os.path.join(td, "missing.jsonl")]), 2)
            with open(p_out, encoding="utf-8") as f:
                self.assertIn("(defmodel a610", f.read())

    def test_mali_g615_csf_defmodel_matches_xspe_conventions(self):
        data = tool.parse_report(MALI_G615_REPORT)
        self.assertTrue(tool.has_mali_data(data))
        self.assertEqual(tool.detect_vendor(data), "mali")
        model = tool.infer_mali_model(data)
        self.assertEqual(model["symbol"], "g615")
        self.assertEqual(model["arch"], 11)
        self.assertEqual(model["arch_minor"], 8)
        self.assertEqual(model["product_major"], 3)
        self.assertEqual(model["kbase_product"], 0xB003)
        self.assertEqual(model["frontend"], ":csf")
        self.assertEqual(model["shader_cores"], 6)
        self.assertTrue(model["scanout_afbc"])

        lisp = tool.render_mali_lisp(data)
        self.assertIn("(in-package :isa.mali)", lisp)
        self.assertIn("(defmodel g615 :family mali :isa mali :role :gpu", lisp)
        self.assertIn(":arch 11 :frontend :csf :arch-minor 8 :product-major 3 :product-majors (3) :kbase-product #xB003", lisp)

        summary = tool.render_mali_summary(data)
        self.assertIn("== Mali Bring-Up Summary ==", summary)
        self.assertIn("Mali-G615 MC6", summary)
        self.assertIn("frontend=csf", summary)

    def test_mali_g57_jm_and_combined_report_auto_vendor(self):
        data = tool.parse_report(MALI_G57_JM_REPORT)
        model = tool.infer_mali_model(data)
        self.assertEqual(model["symbol"], "g57")
        self.assertEqual(model["arch"], 9)
        self.assertEqual(model["frontend"], ":jm")
        self.assertEqual(model["kbase_product"], 0x9001)

        # Combined report from an Adreno phone where Mali cases skipped: auto selects Adreno
        combined = A830_REPORT + "\n" + "\n".join(
            [
                note("mali.device: manufacturer=Xiaomi; model=POCO F8 Pro; dev_mali0=absent; gpuinfo=unreadable(errno=2)"),
                case_line("device properties and Mali sysfs identity", result="skip", reason="unavailable", detail="not a Mali device", suite="mali"),
                case_line("/dev/mali0 kbase version check and GPU properties", result="skip", reason="unavailable", detail="ENOENT", suite="mali"),
            ]
        )
        parsed = tool.parse_report(combined)
        self.assertEqual(tool.detect_vendor(parsed), "adreno")
        with tempfile.TemporaryDirectory() as td:
            p_mali = os.path.join(td, "mali.jsonl")
            with open(p_mali, "w", encoding="utf-8") as f:
                f.write(MALI_G615_REPORT)
            out, err = io.StringIO(), io.StringIO()
            with contextlib.redirect_stdout(out), contextlib.redirect_stderr(err):
                self.assertEqual(tool.main([p_mali, "--format", "lisp"]), 0)
            self.assertIn("(defmodel g615", out.getvalue())


if __name__ == "__main__":
    unittest.main()
