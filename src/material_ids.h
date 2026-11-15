#pragma once
// Append only. The original seven IDs remain the physics/surface vocabulary.
enum MatId {
    MAT_GROUND=0,MAT_ASPHALT,MAT_CONCRETE,MAT_METAL,MAT_WOOD,MAT_SAND,MAT_WHITE,
    MAT_DESERT_SAND,MAT_PLASTER,MAT_STUCCO,MAT_SANDSTONE,MAT_ROCK,MAT_GRAVEL,
    MAT_DRY_SOIL,MAT_MUD,MAT_GRASS_DIRT,MAT_PALM_BARK,MAT_BARK,MAT_WILLOW_BARK,
    MAT_BRICK,MAT_RUSTED_METAL,MAT_CORRUGATED_METAL,MAT_PAINTED_METAL,
    MAT_ROOF_TILES,MAT_RUBBER,MAT_MOSS_ROCK,MAT_STONE_BLOCKS,MAT_CANVAS,MAT_WOOD_PLANKS,MAT_COUNT
};
struct MaterialDesc {
    const char* name;
    int physicalParent;
    float repeatMeters,roughness,metallic;
    bool worldUV;
};
const MaterialDesc& materialDesc(int id);
