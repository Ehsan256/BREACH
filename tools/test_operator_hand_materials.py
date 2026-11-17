"""Material conversion regressions; optionally verify the actual five runtime sets."""
import argparse
import importlib.util
import json
import math
from pathlib import Path
import struct
import subprocess
import sys
import tempfile
import unittest
import zlib

HERE = Path(__file__).resolve().parent
spec = importlib.util.spec_from_file_location("hand_materials",HERE/"build_operator_hand_materials.py")
material = importlib.util.module_from_spec(spec)
spec.loader.exec_module(material)
ASSETS = None


def chunk(kind,data):
    return struct.pack(">I",len(data))+kind+data+struct.pack(">I",zlib.crc32(kind+data)&0xffffffff)


def fixture(width=16,height=16,channels=4,filter_type=0,transparent=False):
    colors = ((170,110,60),(60,40,25),(45,65,40),(23,25,24))
    pixels = bytearray()
    for y in range(height):
        for x in range(width):
            color = colors[(x>=width//2)+2*(y>=height//2)]
            variation = ((x*3+y*7)%7)-3
            pixels.extend(tuple(c+variation for c in color)+(255 if not transparent else 150,))
    source = bytearray()
    previous = bytearray(width*channels)
    for y in range(height):
        row = bytearray()
        for x in range(width):
            row.extend(pixels[(y*width+x)*4:(y*width+x)*4+channels])
        source.append(filter_type)
        for x,value in enumerate(row):
            left=row[x-channels] if x>=channels else 0
            above=previous[x]
            corner=previous[x-channels] if x>=channels else 0
            if filter_type==1:prediction=left
            elif filter_type==2:prediction=above
            elif filter_type==3:prediction=(left+above)//2
            elif filter_type==4:
                values=(left,above,corner);p=left+above-corner
                prediction=min(enumerate(values),key=lambda pair:(abs(p-pair[1]),pair[0]))[1]
            else:prediction=0
            source.append((value-prediction)&255)
        previous=row
    header=struct.pack(">IIBBBBB",width,height,8,6 if channels==4 else 2,0,0,0)
    return material.PNG_SIGNATURE+chunk(b"IHDR",header)+chunk(b"IDAT",zlib.compress(source))+chunk(b"IEND",b""),bytes(pixels)


class ConversionTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.source,cls.source_pixels=fixture()
        cls.files,cls.manifest=material.build(cls.source,"price",size=64,gutter=4)

    def test_rgb_and_rgba_all_five_png_filters_decode_original_pixels(self):
        for channels in (3,4):
            for kind in range(5):
                data,pixels=fixture(channels=channels,filter_type=kind)
                self.assertEqual(material.read_png(data),(16,16,pixels))

    def test_png_crc_truncation_order_and_trailing_data_are_rejected(self):
        corrupt=bytearray(self.source);corrupt[-2]^=1
        cases=(b"not PNG",bytes(corrupt),self.source[:-3],self.source+b"junk",material.PNG_SIGNATURE+chunk(b"IEND",b""))
        for data in cases:
            with self.assertRaises(material.MaterialError):material.read_png(data)

    def test_png_bounded_dimensions_filters_and_decompression_are_rejected(self):
        header=struct.pack(">IIBBBBB",4097,4097,8,6,0,0,0)
        with self.assertRaises(material.MaterialError):material.read_png(material.PNG_SIGNATURE+chunk(b"IHDR",header)+chunk(b"IEND",b""))
        header=struct.pack(">IIBBBBB",2,2,8,6,0,0,0)
        for raw in (b"\x05"+b"\0"*8+b"\0"*9,b"\0"*5000,b"short"):
            with self.assertRaises(material.MaterialError):material.read_png(material.PNG_SIGNATURE+chunk(b"IHDR",header)+chunk(b"IDAT",zlib.compress(raw))+chunk(b"IEND",b""))

    def test_square_opaque_atlas_and_valid_variant_are_required(self):
        for data,variant in ((fixture(16,8)[0],"ghost"),(fixture(15,15)[0],"price"),(fixture(transparent=True)[0],"farah"),(self.source,"missing")):
            with self.assertRaises(material.MaterialError):material.build(data,variant,size=64,gutter=4)

    def test_all_four_materials_keep_their_original_color_without_cross_tile_bleeding(self):
        width,height,pixels=material.read_png(self.files["albedo.png"])
        self.assertEqual((width,height),(64,64))
        bounds=(((167,173),(107,113),(57,63)),((57,63),(37,43),(22,28)),((42,48),(62,68),(37,43)),((20,26),(22,28),(21,27)))
        for y in range(height):
            for x in range(width):
                tile=(x>=32)+2*(y>=32)
                for channel,(low,high) in enumerate(bounds[tile]):self.assertTrue(low<=pixels[(y*width+x)*4+channel]<=high)

    def test_tile_gutters_repeat_the_actual_edge_pixels_for_all_three_maps(self):
        for name,content in self.files.items():
            width,height,pixels=material.read_png(content)
            for tile in range(4):
                ox,oy=tile%2*32,tile//2*32
                for y in range(32):
                    for x in range(32):
                        rx,ry=ox+min(27,max(4,x)),oy+min(27,max(4,y))
                        at=((oy+y)*width+ox+x)*4;edge=(ry*width+rx)*4
                        self.assertEqual(pixels[at:at+4],pixels[edge:edge+4],name)

    def test_flat_source_has_flat_normals_and_material_specific_roughness(self):
        source=material.write_png(16,16,bytes((100,100,100,255))*256)
        files,_=material.build(source,"default",size=64,gutter=4)
        _,_,normal=material.read_png(files["normal.png"])
        self.assertEqual(normal,bytes((128,128,255,255))*4096)
        _,_,rough=material.read_png(files["roughness.png"])
        for tile,surface in enumerate(material.SURFACES["default"]):
            base = material.SURFACE_PROPERTIES[surface][0]
            at=((tile//2*32+16)*64+tile%2*32+16)*4
            self.assertEqual(rough[at:at+4],bytes((int(base*255+.5),)*3+(255,)))

    def test_normal_vectors_are_unit_positive_z_and_neutral_ao(self):
        _,_,pixels=material.read_png(self.files["normal.png"])
        self.assertTrue(any(pixels[i]!=128 for i in range(0,len(pixels),4)))
        for i in range(0,len(pixels),4):
            vector=tuple(pixels[i+j]/127.5-1 for j in range(3))
            self.assertLess(abs(math.sqrt(sum(v*v for v in vector))-1),.012)
            self.assertGreater(vector[2],.9)
            self.assertEqual(pixels[i+3],255)

    def test_roughness_is_grayscale_bounded_and_responds_to_image_detail(self):
        _,_,pixels=material.read_png(self.files["roughness.png"])
        for i in range(0,len(pixels),4):
            self.assertEqual(pixels[i],pixels[i+1]);self.assertEqual(pixels[i],pixels[i+2])
            self.assertTrue(140<=pixels[i]<=248);self.assertEqual(pixels[i+3],255)
        self.assertGreater(len(set(pixels[0::4])),4)

    def test_manifest_hashes_dimensions_uv_and_generation_are_deterministic(self):
        other_files,other_manifest=material.build(self.source,"price",size=64,gutter=4)
        self.assertEqual((self.files,self.manifest),(other_files,other_manifest))
        self.assertEqual(self.manifest["source_sha256"],material.digest(self.source))
        for name,content in self.files.items():self.assertEqual(self.manifest["runtime_sha256"][name],material.digest(content))
        self.assertEqual(self.manifest["tiles"][0]["uv_min"],[4.5/64,4.5/64])
        self.assertEqual(self.manifest["tiles"][3]["uv_max"],[59.5/64,59.5/64])
        self.assertNotIn("source_path",self.manifest)

    def test_failed_cli_conversion_preserves_previous_output(self):
        with tempfile.TemporaryDirectory(prefix="operator materials ") as temporary:
            root=Path(temporary);source=root/"broken image.png";source.write_bytes(b"not PNG")
            output=root/"old output";target=output/"price";target.mkdir(parents=True)
            (target/"albedo.png").write_bytes(self.files["albedo.png"])
            result=subprocess.run([sys.executable,"-I",str(HERE/"build_operator_hand_materials.py"),"--source",str(source),"--variant","price","--output",str(output)],capture_output=True,text=True)
            self.assertNotEqual(result.returncode,0);self.assertIn("Operator hand material error",result.stderr)
            self.assertEqual((target/"albedo.png").read_bytes(),self.files["albedo.png"])


class RuntimeAssetTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        if ASSETS is None:raise unittest.SkipTest("Pass --assets to verify the actual five operator material sets")

    def test_all_five_sources_and_maps_match_their_provenance(self):
        for variant in material.VARIANTS:
            with self.subTest(variant=variant):
                metadata=json.loads((ASSETS/variant/"material.json").read_text())
                self.assertEqual(metadata["variant"],variant)
                self.assertEqual(metadata["source_sha256"],material.digest((ASSETS/"sources"/(variant+".png")).read_bytes()))
                self.assertEqual(metadata["runtime_dimensions"],[1024,1024])
                for name in ("albedo.png","normal.png","roughness.png"):
                    content=(ASSETS/variant/name).read_bytes()
                    self.assertEqual(metadata["runtime_sha256"][name],material.digest(content))
                    self.assertEqual(material.read_png(content)[:2],(1024,1024))

    def test_runtime_albedo_samples_match_original_generated_quadrants(self):
        for variant in material.VARIANTS:
            with self.subTest(variant=variant):
                sw,sh,source=material.read_png((ASSETS/"sources"/(variant+".png")).read_bytes())
                _,_,albedo=material.read_png((ASSETS/variant/"albedo.png").read_bytes())
                for tile in range(4):
                    for x,y in ((0,0),(495,495),(250,250),(100,380),(390,51)):
                        sx=max(0,min(sw//2-1,(x+.5)*(sw//2)/496-.5));sy=max(0,min(sh//2-1,(y+.5)*(sh//2)/496-.5))
                        x0,y0=int(sx),int(sy);fx,fy=sx-x0,sy-y0
                        expected=[]
                        for channel in range(3):
                            total=0
                            for xx,wx in ((x0,1-fx),(min(sw//2-1,x0+1),fx)):
                                for yy,wy in ((y0,1-fy),(min(sh//2-1,y0+1),fy)):
                                    total+=source[((tile//2*(sh//2)+yy)*sw+tile%2*(sw//2)+xx)*4+channel]*wx*wy
                            expected.append(int(total+.5))
                        at=((tile//2*512+8+y)*1024+tile%2*512+8+x)*4
                        self.assertEqual(albedo[at:at+3],bytes(expected))

    def test_five_variants_have_distinct_visible_materials_and_nonflat_detail(self):
        hashes=set()
        for variant in material.VARIANTS:
            content=(ASSETS/variant/"albedo.png").read_bytes();hashes.add(material.digest(content))
            _,_,normal=material.read_png((ASSETS/variant/"normal.png").read_bytes())
            _,_,rough=material.read_png((ASSETS/variant/"roughness.png").read_bytes())
            self.assertGreater(len(set(normal[0::4])),6,variant)
            self.assertGreater(len(set(rough[0::4])),8,variant)
            self.assertTrue(all(alpha==255 for alpha in normal[3::4]),variant)
            self.assertTrue(all(140<=value<=248 for value in rough[0::4]),variant)
        self.assertEqual(len(hashes),5)


if __name__ == "__main__":
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--assets",type=Path)
    args,remaining=parser.parse_known_args();ASSETS=args.assets
    unittest.main(argv=[sys.argv[0]]+remaining)
