// SPDX-FileCopyrightText: Copyright 2026 Amberlith contributors
// SPDX-License-Identifier: GPL-3.0-or-later

#include "patchref.h"

#include <stdbool.h>
#include <string.h>

static int HexVal(uint8_t c) {
    if (c >= '0' && c <= '9') {
        return (int)(c - '0');
    }
    if (c >= 'a' && c <= 'f') {
        return (int)(c - 'a' + 10);
    }
    if (c >= 'A' && c <= 'F') {
        return (int)(c - 'A' + 10);
    }
    return -1;
}

static int32_t IpsPass(const uint8_t *patch, size_t patch_len, uint8_t *target, size_t target_len,
                       size_t header_skip, bool is32, bool apply) {
    size_t pos = 5u;
    const size_t off_sz = is32 ? 4u : 3u;
    for (;;) {
        if (pos + off_sz > patch_len) {
            return -1;
        }
        if (is32) {
            if (memcmp(patch + pos, "EEOF", 4u) == 0) {
                return 0;
            }
        } else {
            if (memcmp(patch + pos, "EOF", 3u) == 0) {
                return 0;
            }
        }
        uint64_t off = 0;
        for (size_t i = 0; i < off_sz; ++i) {
            off = (off << 8) | patch[pos++];
        }
        if (pos + 2u > patch_len) {
            return -1;
        }
        const uint16_t sz = (uint16_t)(((uint16_t)patch[pos] << 8) | patch[pos + 1u]);
        pos += 2u;
        if (sz == 0u) {
            if (pos + 3u > patch_len) {
                return -1;
            }
            const uint16_t rle_len = (uint16_t)(((uint16_t)patch[pos] << 8) | patch[pos + 1u]);
            const uint8_t val = patch[pos + 2u];
            pos += 3u;
            const uint64_t end = off + rle_len;
            if (end > header_skip) {
                const uint64_t start = off > header_skip ? (off - header_skip) : 0u;
                const uint64_t eff_end = end - header_skip;
                if (eff_end > target_len) {
                    return -1;
                }
                if (apply) {
                    memset(target + start, val, (size_t)(eff_end - start));
                }
            }
        } else {
            if (pos + sz > patch_len) {
                return -1;
            }
            const uint64_t end = off + sz;
            if (end > header_skip) {
                const uint64_t skip_in = off < header_skip ? (header_skip - off) : 0u;
                const uint64_t start = off > header_skip ? (off - header_skip) : 0u;
                const uint64_t eff_len = (uint64_t)sz - skip_in;
                if (start + eff_len > target_len) {
                    return -1;
                }
                if (apply) {
                    memcpy(target + start, patch + pos + skip_in, (size_t)eff_len);
                }
            }
            pos += sz;
        }
    }
}

int32_t PatchIpsApply(const uint8_t *patch, size_t patch_len, uint8_t *target, size_t target_len,
                      size_t header_skip) {
    if (patch_len < 8u) {
        return -1;
    }
    bool is32;
    if (memcmp(patch, "PATCH", 5u) == 0) {
        is32 = false;
    } else if (memcmp(patch, "IPS32", 5u) == 0) {
        is32 = true;
    } else {
        return -1;
    }
    if (IpsPass(patch, patch_len, target, target_len, header_skip, is32, false) != 0) {
        return -1;
    }
    return IpsPass(patch, patch_len, target, target_len, header_skip, is32, true);
}

static size_t TrimCommentEnd(const uint8_t *line, size_t len) {
    bool in_str = false;
    for (size_t i = 0; i < len; ++i) {
        if (in_str) {
            if (line[i] == '\\' && i + 1u < len) {
                ++i;
            } else if (line[i] == '"') {
                in_str = false;
            }
        } else {
            if (line[i] == '"') {
                in_str = true;
            } else if (line[i] == '#') {
                return i;
            } else if (line[i] == '/' && i + 1u < len && line[i + 1u] == '/') {
                return i;
            }
        }
    }
    return len;
}

static bool ParseSignedInt(const uint8_t *s, size_t len, int64_t *out) {
    size_t i = 0;
    while (i < len && (s[i] == ' ' || s[i] == '\t')) {
        ++i;
    }
    if (i >= len) {
        return false;
    }
    bool neg = false;
    if (s[i] == '-') {
        neg = true;
        ++i;
    } else if (s[i] == '+') {
        ++i;
    }
    int base = 10;
    if (i + 1u < len && s[i] == '0' && (s[i + 1u] == 'x' || s[i + 1u] == 'X')) {
        base = 16;
        i += 2u;
    }
    if (i >= len) {
        return false;
    }
    int64_t v = 0;
    bool any = false;
    while (i < len && s[i] != ' ' && s[i] != '\t') {
        const int d = HexVal(s[i]);
        if (d < 0 || d >= base) {
            return false;
        }
        v = v * base + d;
        any = true;
        ++i;
    }
    if (!any) {
        return false;
    }
    *out = neg ? -v : v;
    return true;
}

int32_t PatchPchtxtBuildId(const uint8_t *text, size_t text_len, uint8_t out_id[32]) {
    memset(out_id, 0, 32u);
    size_t pos = 0;
    while (pos < text_len) {
        size_t end = pos;
        while (end < text_len && text[end] != '\n' && text[end] != '\r') {
            ++end;
        }
        const size_t clen = TrimCommentEnd(text + pos, end - pos);
        const uint8_t *line = text + pos;
        size_t i = 0;
        while (i < clen && (line[i] == ' ' || line[i] == '\t')) {
            ++i;
        }
        if (clen - i >= 8u && memcmp(line + i, "@nsobid-", 8u) == 0) {
            i += 8u;
            size_t n = 0;
            while (i + 1u < clen && line[i] != ' ' && line[i] != '\t') {
                if (n >= 32u) {
                    return -1;
                }
                const int hi = HexVal(line[i]);
                const int lo = HexVal(line[i + 1u]);
                if (hi < 0 || lo < 0) {
                    return -1;
                }
                out_id[n++] = (uint8_t)((hi << 4) | lo);
                i += 2u;
            }
            return n > 0u ? 1 : -1;
        }
        pos = end;
        while (pos < text_len && (text[pos] == '\n' || text[pos] == '\r')) {
            ++pos;
        }
    }
    return 0;
}

static int32_t PchtxtPass(const uint8_t *text, size_t text_len, uint8_t *target, size_t target_len,
                          size_t header_skip, bool apply) {
    bool enabled = false;
    bool little_endian = false;
    int64_t offset_shift = 0;
    size_t pos = 0;

    while (pos < text_len) {
        size_t end = pos;
        while (end < text_len && text[end] != '\n' && text[end] != '\r') {
            ++end;
        }
        size_t clen = TrimCommentEnd(text + pos, end - pos);
        const uint8_t *line = text + pos;
        size_t i = 0;
        while (i < clen && (line[i] == ' ' || line[i] == '\t')) {
            ++i;
        }
        while (clen > i && (line[clen - 1u] == ' ' || line[clen - 1u] == '\t')) {
            --clen;
        }
        if (i < clen) {
            const size_t rem = clen - i;
            if (line[i] == '@') {
                if (rem == 8u && memcmp(line + i, "@enabled", 8u) == 0) {
                    enabled = true;
                } else if (rem == 9u && memcmp(line + i, "@disabled", 9u) == 0) {
                    enabled = false;
                } else if (rem == 7u && memcmp(line + i, "@little", 7u) == 0) {
                    little_endian = true;
                } else if (rem == 4u && memcmp(line + i, "@big", 4u) == 0) {
                    little_endian = false;
                } else if (rem == 5u && memcmp(line + i, "@stop", 5u) == 0) {
                    break;
                } else if (rem >= 8u && memcmp(line + i, "@nsobid-", 8u) == 0) {
                    // Metadata line
                } else if (rem >= 6u && memcmp(line + i, "@flag ", 6u) == 0) {
                    const uint8_t *f = line + i + 6u;
                    const size_t flen = rem - 6u;
                    if (flen >= 13u && memcmp(f, "offset_shift ", 13u) == 0) {
                        if (!ParseSignedInt(f + 13u, flen - 13u, &offset_shift)) {
                            return -1;
                        }
                    }
                } else {
                    return -1;
                }
            } else if (enabled) {
                // Parse hex offset
                size_t j = i;
                uint64_t raw_off = 0;
                while (j < clen && line[j] != ' ' && line[j] != '\t') {
                    const int d = HexVal(line[j]);
                    if (d < 0) {
                        return -1;
                    }
                    raw_off = (raw_off << 4) | (uint64_t)d;
                    ++j;
                }
                while (j < clen && (line[j] == ' ' || line[j] == '\t')) {
                    ++j;
                }
                if (j >= clen) {
                    return -1;
                }
                uint8_t bytes[256];
                size_t nbytes = 0;
                if (line[j] == '"') {
                    ++j;
                    bool closed = false;
                    while (j < clen) {
                        if (line[j] == '"') {
                            closed = true;
                            ++j;
                            break;
                        }
                        if (nbytes >= sizeof(bytes)) {
                            return -1;
                        }
                        if (line[j] == '\\' && j + 1u < clen) {
                            ++j;
                            if (line[j] == 'n') {
                                bytes[nbytes++] = '\n';
                            } else if (line[j] == 'r') {
                                bytes[nbytes++] = '\r';
                            } else if (line[j] == 't') {
                                bytes[nbytes++] = '\t';
                            } else {
                                bytes[nbytes++] = line[j];
                            }
                        } else {
                            bytes[nbytes++] = line[j];
                        }
                        ++j;
                    }
                    if (!closed) {
                        return -1;
                    }
                } else {
                    const size_t hlen = clen - j;
                    if ((hlen & 1u) != 0u || hlen / 2u > sizeof(bytes)) {
                        return -1;
                    }
                    for (size_t k = 0; k < hlen; k += 2u) {
                        const int hi = HexVal(line[j + k]);
                        const int lo = HexVal(line[j + k + 1u]);
                        if (hi < 0 || lo < 0) {
                            return -1;
                        }
                        bytes[nbytes++] = (uint8_t)((hi << 4) | lo);
                    }
                    if (little_endian && nbytes > 1u) {
                        for (size_t k = 0; k < nbytes / 2u; ++k) {
                            const uint8_t tmp = bytes[k];
                            bytes[k] = bytes[nbytes - 1u - k];
                            bytes[nbytes - 1u - k] = tmp;
                        }
                    }
                }
                const int64_t eff = (int64_t)raw_off + offset_shift - (int64_t)header_skip;
                if (eff < 0 || (uint64_t)eff + nbytes > target_len) {
                    return -1;
                }
                if (apply) {
                    memcpy(target + (size_t)eff, bytes, nbytes);
                }
            }
        }
        pos = end;
        while (pos < text_len && (text[pos] == '\n' || text[pos] == '\r')) {
            ++pos;
        }
    }
    return 0;
}

int32_t PatchPchtxtApply(const uint8_t *text, size_t text_len, uint8_t *target, size_t target_len,
                         size_t header_skip) {
    if (PchtxtPass(text, text_len, target, target_len, header_skip, false) != 0) {
        return -1;
    }
    return PchtxtPass(text, text_len, target, target_len, header_skip, true);
}
