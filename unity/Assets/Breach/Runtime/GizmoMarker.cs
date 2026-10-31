using UnityEngine;

namespace Breach
{
    // Runtime assembly so serialized scene references also survive player builds.
    public sealed class GizmoMarker : MonoBehaviour
    {
        public Color color = Color.white;
        public Vector3 size = Vector3.one;

        void OnDrawGizmos()
        {
            Gizmos.color = color;
            Gizmos.DrawWireSphere(transform.position + Vector3.up * 0.3f, 0.35f);
            if (size != Vector3.one) Gizmos.DrawWireCube(transform.position, size);
        }
    }
}
