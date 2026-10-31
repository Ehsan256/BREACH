// BREACH .bmesh reader: imports the native engine's visual level geometry.
//
// Source: meshes/<key>.bmesh next to the map JSON, written by `Breach.exe --exportgeo`.
// Binary format (little endian, see src/geo_export.cpp writeMeshFile):
//   "BMESH1\0", u32 materialCount, then per material
//     i32 matId, u32 vertexCount, u32 indexCount,
//     Vertex[vertexCount] = pos(3f) normal(3f) uv(2f) colour(3f)   // 44 bytes
//     u32[indexCount]
//
// One Unity Mesh per world material. Positions, normals, uvs and vertex colours are
// converted from native right-handed space by reflecting Z. Triangle winding is
// reversed to keep the geometric normals consistent after that reflection.
using System.Collections.Generic;
using System.IO;
using UnityEngine;
using UnityEngine.Rendering;

namespace Breach.EditorTools
{
    public static class BMeshImporter
    {
        /// <summary>Where imported mesh assets are stored: &lt;folder&gt;/&lt;mapKey&gt;/&lt;mat&gt;.asset.</summary>
        public const string MeshAssetFolder = "Assets/Breach/Art/Meshes";

        /// <summary>MatId order from src/game.h (MAT_GROUND .. MAT_WHITE).</summary>
        public static readonly string[] MatKeys = { "ground", "asphalt", "concrete", "metal", "wood", "sand", "white" };

        public static void Load(string path, List<Mesh> meshes, List<int> matIds)
        {
            using var f = new FileStream(path, FileMode.Open, FileAccess.Read);
            using var r = new BinaryReader(f);
            byte[] magic = r.ReadBytes(7);
            if (magic.Length != 7 || magic[0] != 'B' || magic[1] != 'M' || magic[2] != 'E'
                || magic[3] != 'S' || magic[4] != 'H' || magic[5] != '1' || magic[6] != 0)
                throw new InvalidDataException("not a BMESH1 file");

            uint matCount = r.ReadUInt32();
            for (uint m = 0; m < matCount; m++)
            {
                int mat = r.ReadInt32();
                uint nv = r.ReadUInt32();
                uint ni = r.ReadUInt32();

                var v = new Vector3[nv];
                var n = new Vector3[nv];
                var uv = new Vector2[nv];
                var col = new Color[nv];
                for (uint i = 0; i < nv; i++)
                {
                    v[i] = NativeSpace.ToUnity(new Vector3(r.ReadSingle(), r.ReadSingle(), r.ReadSingle()));
                    n[i] = NativeSpace.ToUnity(new Vector3(r.ReadSingle(), r.ReadSingle(), r.ReadSingle()));
                    uv[i] = new Vector2(r.ReadSingle(), r.ReadSingle());
                    col[i] = new Color(r.ReadSingle(), r.ReadSingle(), r.ReadSingle(), 1f);
                }

                var tri = new int[ni];
                for (uint i = 0; i < ni; i++) tri[i] = unchecked((int)r.ReadUInt32());
                for (uint i = 0; i + 2 < ni; i += 3)
                {
                    (tri[i + 1], tri[i + 2]) = (tri[i + 2], tri[i + 1]);
                }

                var mesh = new Mesh();
                mesh.indexFormat = (nv > 65000 || ni > 190000) ? IndexFormat.UInt32 : IndexFormat.UInt16;
                mesh.vertices = v;
                mesh.normals = n;
                mesh.uv = uv;
                mesh.colors = col;
                mesh.triangles = tri;
                mesh.RecalculateBounds();
                mesh.RecalculateTangents(); // tangent-space normal and height maps need this basis

                meshes.Add(mesh);
                matIds.Add(mat);
            }
        }
    }
}
