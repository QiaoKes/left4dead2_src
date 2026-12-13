"""Report original model reflection masks for reviewed Remix assignments."""
import json
import re
import runpy
import zlib
from pathlib import Path

from PIL import Image

SCAN = runpy.run_path(str(Path(__file__).with_name('remix-hashes.py')))


def measure(data, alpha):
    top = next((item for item in SCAN['levels'](data) if item[0] == 0), None)
    if not top or top[3] not in (13, 15) or max(top[1:3]) > 4096:
        raise ValueError('Expected a reviewed DXT1 or DXT5 2D texture')
    _, w, h, fmt, blocks = top
    image = Image.frombytes('RGBA', (w, h), bytes(blocks), 'bcn', 1 if fmt == 13 else 3)
    mask = image.getchannel('A') if alpha else image.convert('RGB')
    colors = mask.getcolors(65536)
    return dict(width=w, height=h, channel='A' if alpha else 'RGB',
                extrema=mask.getextrema(), colors=len(colors) if colors else '>65536')


def main():
    game = SCAN['GAME']
    audit = json.loads((SCAN['PERF'] / 'remix-all-audit.json').read_text(encoding='utf-8'))
    files = {}
    for folder in SCAN['FOLDERS']:
        for name, item in SCAN['directory'](game / folder / 'pak01_dir.vpk'):
            files.setdefault(name, item)

    def read(name):
        chunk, pos, size, prefix, crc = files[name]
        with chunk.open('rb') as stream:
            stream.seek(pos)
            data = prefix + stream.read(size)
        if zlib.crc32(data) != crc:
            raise ValueError(name)
        return data, f'{crc:08x}'

    records = []
    for row in audit['matches']:
        for vmt in row.get('baseReferences', []):
            if not vmt.startswith('materials/models/props'):
                continue
            text, crc = read(vmt)
            text = re.sub(r'//[^\r\n]*', '', text.decode('latin1')).lower()
            masks = [v for k, v in SCAN['texture_refs'](text) if k == '$envmapmask']
            alpha = bool(re.search(r'(?:^|[\s{])"?\$basealphaenvmapmask"?\s+"?1"?(?=\s|}|$)', text))
            if not (masks or alpha):
                continue
            if len(masks)+int(alpha) != 1:
                raise ValueError('Ambiguous mask in '+vmt)
            file = row['vtf'] if alpha else masks[0]
            pixels, mask_crc = read(file)
            if alpha and mask_crc != row['crc']:
                raise ValueError('Stale stock identity in '+vmt)
            records.append(dict(hash=row['hash'], material=vmt, materialCRC=crc, mask=file,
                                maskCRC=mask_crc, **measure(pixels, alpha)))
    print(json.dumps(records, indent=2))


if __name__ == '__main__':
    main()
