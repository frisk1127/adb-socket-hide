#!/usr/bin/env python3
"""Compare every explicitly accessed structure field with the running kernel BTF."""
import json
from pathlib import Path
import struct
import sys


def elf_section(path, wanted):
    data = Path(path).read_bytes()
    if data[:6] != b'\x7fELF\x02\x01':
        raise ValueError('Expected little-endian ELF64')
    offset = struct.unpack_from('<Q', data, 40)[0]
    width, count, strings_index = struct.unpack_from('<HHH', data, 58)
    sections = [struct.unpack_from('<IIQQQQIIQQ', data, offset + i * width) for i in range(count)]
    strings = sections[strings_index]
    names = data[strings[4]:strings[4] + strings[5]]
    for section in sections:
        name = names[section[0]:].split(b'\0', 1)[0].decode()
        if name == wanted:
            return data[section[4]:section[4] + section[5]]
    raise ValueError('Missing ELF section ' + wanted)


def btf_types(path):
    data = Path(path).read_bytes()
    magic, version, flags, header, toff, tlen, soff, slen = struct.unpack_from('<HBBIIIII', data)
    if magic != 0xeb9f or version != 1:
        raise ValueError('Unsupported BTF format')
    strings = data[header + soff:header + soff + slen]

    def name(offset):
        return strings[offset:strings.index(b'\0', offset)].decode()

    items = [None]
    position, end = header + toff, header + toff + tlen
    while position < end:
        noff, info, size = struct.unpack_from('<III', data, position)
        position += 12
        kind, count, flagged = (info >> 24) & 31, info & 0xffff, bool(info >> 31)
        item = {'name': name(noff), 'kind': kind, 'size': size, 'members': []}
        if kind in (4, 5):
            for i in range(count):
                member, member_type, bits = struct.unpack_from('<III', data, position + i * 12)
                item['members'].append((name(member), member_type, bits & 0xffffff if flagged else bits))
        lengths = {1: 4, 3: 12, 4: count * 12, 5: count * 12, 6: count * 8,
                   13: count * 8, 14: 4, 15: count * 12, 17: 4, 19: count * 12}
        position += lengths.get(kind, 0)
        items.append(item)
    if position != end:
        raise ValueError('Invalid BTF type stream')
    return items


def main():
    types = btf_types(sys.argv[2])

    def resolve(index):
        while types[index]['kind'] in (8, 9, 10, 11, 18):
            index = types[index]['size']
        return types[index]

    def member_offset(item, field, base=0):
        for name, member_type, bits in item['members']:
            if name == field:
                return base + bits // 8
            if not name:
                nested = resolve(member_type)
                result = member_offset(nested, field, base + bits // 8)
                if result is not None:
                    return result
        return None

    compiled = elf_section(sys.argv[1], '.adbhide.layout')
    result = []
    for offset in range(0, len(compiled), 88):
        raw_type, raw_member, expected_offset, expected_size = struct.unpack_from('<32s48sII', compiled, offset)
        type_name = raw_type.split(b'\0', 1)[0].decode()
        field = raw_member.split(b'\0', 1)[0].decode()
        matches = [t for t in types[1:] if t['kind'] == 4 and t['name'] == type_name]
        actual = None
        for match in matches:
            candidate = match['size'] if field == '$size' else member_offset(match, field)
            if candidate is not None:
                actual = candidate
                break
        expected = expected_size if field == '$size' else expected_offset
        result.append({'type': type_name, 'member': field, 'compiled': expected,
                       'runtime': actual, 'matches': actual == expected})
    print(json.dumps(result, indent=2))
    return 0 if result and all(row['matches'] for row in result) else 1


if __name__ == '__main__':
    sys.exit(main())
