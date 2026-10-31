using UnityEngine;

namespace Breach
{
    public static class NativeSpace
    {
        // Native: right-handed, forward -Z. Unity: left-handed, forward +Z.
        // Apply once at the presentation boundary; JSON and simulation stay native.
        public static Vector3 ToUnity(Vector3 v) => new Vector3(v.x, v.y, -v.z);
    }
}
