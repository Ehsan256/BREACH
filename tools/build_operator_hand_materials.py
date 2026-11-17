"""Prepare runtime material maps from an original generated four-tile PNG atlas.

No artwork is synthesized here. Albedo comes from the supplied image; small
normal/roughness variations are estimates derived from its local luminance.
Uses Python 3.9+ standard library only; runtime builds consume the checked-in PNGs.
"""
import argparse
import hashlib
import json
import math
from pathlib import Path
import struct
import zlib

VARIANTS = ("ghost", "price", "soap", "farah", "default")
TILES = ("glove_back", "palm", "sleeve", "protection_trim")
# Match the surfaces visible in the authored atlas/reference set. Soft cloth
# reinforcement and padded leather must not inherit molded-rubber highlights.
SURFACES = {
    "ghost": ("leather", "suede", "cloth", "rubber"),
    "price": ("leather", "suede", "cloth", "leather"),
    "soap": ("cloth", "suede", "cloth", "rubber"),
    "farah": ("cloth", "suede", "cloth", "cloth"),
    "default": ("leather", "suede", "cloth", "leather"),
}
SURFACE_PROPERTIES = {"leather": (.74, 2.2), "suede": (.88, 1.8), "cloth": (.92, 2.6), "rubber": (.66, 2.0)}
SIZE, GUTTER = 1024, 8
PNG_SIGNATURE = b"\x89PNG\r\n\x1a\n"


class MaterialError(ValueError):
    pass


def digest(data):
    return hashlib.sha256(data).hexdigest()


def read_png(data):
    """Decode bounded, CRC-checked, non-interlaced 8-bit RGB/RGBA PNG data."""
    if len(data) > 80 * 1024 * 1024 or not data.startswith(PNG_SIGNATURE):
        raise MaterialError("Expected a PNG smaller than 80 MiB")
    offset, width, height, channels = 8, 0, 0, 0
    payload, ended, idat_seen, idat_closed = bytearray(), False, False, False
    while offset < len(data):
        if offset + 12 > len(data):
            raise MaterialError("Truncated PNG chunk")
        length = struct.unpack_from(">I", data, offset)[0]
        kind = data[offset+4:offset+8]
        if length > len(data) - offset - 12:
            raise MaterialError("PNG chunk exceeds input")
        content = data[offset+8:offset+8+length]
        crc = struct.unpack_from(">I", data, offset+8+length)[0]
        if zlib.crc32(kind+content) & 0xffffffff != crc:
            raise MaterialError("PNG checksum mismatch")
        offset += length + 12
        if not width and kind != b"IHDR":
            raise MaterialError("PNG must start with IHDR")
        if kind == b"IHDR":
            if width or length != 13:
                raise MaterialError("Duplicate or invalid PNG header")
            width, height, depth, mode, compression, filtering, interlace = struct.unpack(">IIBBBBB", content)
            if not 2 <= width <= 4096 or not 2 <= height <= 4096 or depth != 8 or mode not in (2, 6) or compression or filtering or interlace:
                raise MaterialError("Only non-interlaced 8-bit RGB/RGBA PNGs up to 4096 square are supported")
            channels = 3 if mode == 2 else 4
        elif kind == b"IDAT":
            if idat_closed:
                raise MaterialError("Non-contiguous PNG image chunks")
            idat_seen = True
            payload.extend(content)
        elif kind == b"IEND":
            if length or not idat_seen or offset != len(data):
                raise MaterialError("Invalid PNG end or trailing bytes")
            ended = True
            break
        else:
            if idat_seen:
                idat_closed = True
            if kind[0] & 32 == 0 and kind != b"PLTE":
                raise MaterialError("Unsupported critical PNG chunk")
    if not ended:
        raise MaterialError("Missing PNG end")
    stride = width * channels
    expected = height * (stride + 1)
    try:
        decoder = zlib.decompressobj()
        raw = decoder.decompress(bytes(payload), expected+1)
        if len(raw) != expected or not decoder.eof or decoder.unused_data or decoder.unconsumed_tail:
            raise MaterialError("PNG image size does not match bounded header")
    except zlib.error as error:
        raise MaterialError("Invalid compressed PNG image") from error
    pixels, previous = bytearray(width*height*4), bytearray(stride)
    for y in range(height):
        start = y*(stride+1)
        filter_type, row = raw[start], bytearray(raw[start+1:start+1+stride])
        if filter_type > 4:
            raise MaterialError("Unsupported PNG row filter")
        for x in range(stride):
            left = row[x-channels] if x >= channels else 0
            above = previous[x]
            corner = previous[x-channels] if x >= channels else 0
            if filter_type == 1:
                prediction = left
            elif filter_type == 2:
                prediction = above
            elif filter_type == 3:
                prediction = (left+above)//2
            elif filter_type == 4:
                p = left+above-corner
                a, b, c = abs(p-left), abs(p-above), abs(p-corner)
                prediction = left if a <= b and a <= c else above if b <= c else corner
            else:
                prediction = 0
            row[x] = (row[x]+prediction) & 255
        for x in range(width):
            src, dst = x*channels, (y*width+x)*4
            pixels[dst:dst+3] = row[src:src+3]
            pixels[dst+3] = row[src+3] if channels == 4 else 255
        previous = row
    return width, height, bytes(pixels)


def write_png(width, height, pixels):
    if len(pixels) != width*height*4:
        raise MaterialError("RGBA pixel buffer has the wrong size")
    def chunk(kind, content):
        return struct.pack(">I", len(content))+kind+content+struct.pack(">I", zlib.crc32(kind+content)&0xffffffff)
    # Sub filtering substantially reduces texture sizes and is deterministic.
    rows = bytearray()
    for y in range(height):
        row = pixels[y*width*4:(y+1)*width*4]
        rows.append(1)
        rows.extend((value-(row[x-4] if x >= 4 else 0))&255 for x, value in enumerate(row))
    return PNG_SIGNATURE+chunk(b"IHDR", struct.pack(">IIBBBBB", width,height,8,6,0,0,0))+chunk(b"IDAT", zlib.compress(bytes(rows),9))+chunk(b"IEND", b"")


def sample_tile(pixels, width, height, tile, size):
    """Bilinear resample inside a single quadrant, never across materials."""
    sw, sh = width//2, height//2
    ox, oy = tile%2*sw, tile//2*sh
    output = bytearray(size*size*4)
    for y in range(size):
        sy = max(0., min(sh-1., (y+.5)*sh/size-.5))
        y0, fy = int(sy), sy-int(sy)
        y1 = min(sh-1,y0+1)
        for x in range(size):
            sx = max(0., min(sw-1., (x+.5)*sw/size-.5))
            x0, fx = int(sx), sx-int(sx)
            x1 = min(sw-1,x0+1)
            a, b = ((oy+y0)*width+ox+x0)*4, ((oy+y0)*width+ox+x1)*4
            c, d = ((oy+y1)*width+ox+x0)*4, ((oy+y1)*width+ox+x1)*4
            dst = (y*size+x)*4
            for ch in range(3):
                top = pixels[a+ch]*(1-fx)+pixels[b+ch]*fx
                bottom = pixels[c+ch]*(1-fx)+pixels[d+ch]*fx
                output[dst+ch] = int(top*(1-fy)+bottom*fy+.5)
            output[dst+3] = 255
    return output


def derived_maps(albedo, size, surface):
    """Conservative image-derived microdetail, not recovered physical PBR data."""
    luminance = [(.2126*albedo[i]+.7152*albedo[i+1]+.0722*albedo[i+2])/255 for i in range(0,len(albedo),4)]
    detail = [0.]*(size*size)
    # Remove broad color/shading variations before treating luminance as height.
    for y in range(size):
        for x in range(size):
            around = [luminance[min(size-1,max(0,y+dy))*size+min(size-1,max(0,x+dx))] for dy in (-2,0,2) for dx in (-2,0,2)]
            detail[y*size+x] = max(-.12,min(.12,luminance[y*size+x]-sum(around)/9))
    normal, roughness = bytearray(size*size*4), bytearray(size*size*4)
    base_roughness, strength = SURFACE_PROPERTIES[surface]
    for y in range(size):
        for x in range(size):
            at = y*size+x
            dx = (detail[y*size+min(size-1,x+1)]-detail[y*size+max(0,x-1)])*strength
            dy = (detail[min(size-1,y+1)*size+x]-detail[max(0,y-1)*size+x])*strength
            inv = 1/math.sqrt(1+dx*dx+dy*dy)
            normal[at*4:at*4+4] = bytes((int((-dx*inv*.5+.5)*255+.5),int((-dy*inv*.5+.5)*255+.5),int((inv*.5+.5)*255+.5),255))
            value = int(max(.55,min(.97,base_roughness-detail[at]*.48))*255+.5)
            roughness[at*4:at*4+4] = bytes((value,value,value,255))
    return normal, roughness


def place_padded(atlas, tile_pixels, tile, size, gutter):
    width, inner = size*2, size-2*gutter
    ox, oy = tile%2*size, tile//2*size
    for y in range(size):
        sy = min(inner-1,max(0,y-gutter))
        for x in range(size):
            sx = min(inner-1,max(0,x-gutter))
            src, dst = (sy*inner+sx)*4, ((oy+y)*width+ox+x)*4
            atlas[dst:dst+4] = tile_pixels[src:src+4]


def build(source, variant, size=SIZE, gutter=GUTTER):
    if variant not in VARIANTS:
        raise MaterialError("Unknown operator material variant")
    if size < 32 or size > 2048 or size%2 or gutter < 1 or gutter*4 >= size:
        raise MaterialError("Invalid runtime atlas dimensions or padding")
    width, height, pixels = read_png(source)
    if width != height or width%2:
        raise MaterialError("Source must be a square atlas with four equal quadrants")
    if any(a != 255 for a in pixels[3::4]):
        raise MaterialError("Material source must be opaque")
    tile_size, inner = size//2, size//2-2*gutter
    buffers = [bytearray(size*size*4) for _ in range(3)]
    tile_info = []
    for tile, name in enumerate(TILES):
        albedo = sample_tile(pixels,width,height,tile,inner)
        surface = SURFACES[variant][tile]
        roughness_base, normal_strength = SURFACE_PROPERTIES[surface]
        normal, roughness = derived_maps(albedo,inner,surface)
        for target, content in zip(buffers,(albedo,normal,roughness)):
            place_padded(target,content,tile,tile_size,gutter)
        tile_info.append({"name":name,"surface":surface,"quadrant":tile,"uv_min":[(tile%2*tile_size+gutter+.5)/size,(tile//2*tile_size+gutter+.5)/size],"uv_max":[(tile%2*tile_size+gutter+inner-.5)/size,(tile//2*tile_size+gutter+inner-.5)/size],"base_roughness":roughness_base,"normal_strength":normal_strength})
    files = {name:write_png(size,size,buffer) for name,buffer in zip(("albedo.png","normal.png","roughness.png"),buffers)}
    manifest = {"format":"BREACH_OPERATOR_HAND_MATERIAL_1","variant":variant,"source_sha256":digest(source),"source_dimensions":[width,height],"runtime_dimensions":[size,size],"gutter_pixels":gutter,"row_order":"top row first; increasing V moves down the source image","normal_convention":"tangent-space positive Y; RGB; alpha 255 (neutral AO)","derivation":"Albedo resampled only within each supplied source quadrant. Normal and roughness are conservative estimates from local luminance detail, not measured physical maps.","tiles":tile_info,"runtime_sha256":{name:digest(content) for name,content in files.items()}}
    return files, manifest


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--source",required=True,type=Path)
    parser.add_argument("--variant",required=True,choices=VARIANTS)
    parser.add_argument("--output",type=Path,default=Path("assets/operators/hands"))
    args = parser.parse_args()
    try:
        files, manifest = build(args.source.read_bytes(),args.variant)
        manifest["source_file"] = args.source.name
        files["material.json"] = (json.dumps(manifest,indent=2)+"\n").encode("utf-8")
        target = args.output/args.variant
        target.mkdir(parents=True,exist_ok=True)
        for name,content in files.items():
            temporary = target/(name+".tmp")
            temporary.write_bytes(content)
            temporary.replace(target/name)
        print(f"{args.variant}: generated albedo, normal and roughness maps from {args.source.name}; {SIZE}x{SIZE}, four padded material tiles")
    except (OSError,MaterialError) as error:
        parser.exit(1,f"Operator hand material error: {error}\n")


if __name__ == "__main__":
    main()
