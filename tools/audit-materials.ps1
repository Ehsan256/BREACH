param(
    [string]$GeometryCsv,
    [string]$OutFile
)
# Join the headless native geometry audit with the shipped texture files and their existing licence record.
# Run --alltests first to refresh GeometryCsv. This describes the default loader, not MW4_NOPBR overrides.
$ErrorActionPreference='Stop'
if(!$GeometryCsv){$GeometryCsv=Join-Path $PSScriptRoot '..\build\map-material-audit.csv'}
if(!$OutFile){$OutFile=Join-Path $PSScriptRoot '..\docs\maps\native-material-audit.csv'}
Add-Type -AssemblyName System.Drawing
$repoRoot=Split-Path -Parent $PSScriptRoot
$sourceByMaterial=@{}
$scannedByMaterial=@{}
$descriptors=@{}
foreach($line in Get-Content -LiteralPath (Join-Path $repoRoot 'src/material_ids.cpp')) {
    if($line -match '\{"([^"]+)",(MAT_\w+),([\d.]+)f?,([\d.]+)f?,([\d.]+)f?,(true|false)\}') {
        $descriptors[$Matches[1]]=@{Parent=$Matches[2];Repeat=$Matches[3];WorldUV=$Matches[6] -eq 'true'}
    }
}
$sourceManifest=Join-Path $repoRoot 'assets/pbr/sources.json'
if(Test-Path -LiteralPath $sourceManifest) {
    foreach($item in (Get-Content -LiteralPath $sourceManifest -Raw | ConvertFrom-Json).materials) {
        $scannedByMaterial[$item.folder]=$item
        $sourceByMaterial[$item.folder]=@{Id=$item.asset;Url=$item.url}
    }
}
foreach($line in Get-Content -LiteralPath (Join-Path $repoRoot 'assets\pbr\LICENSES.txt')){
    if($line -match '^(ground|asphalt|concrete|metal|wood|sand)\s+(\S+)\s+(https://\S+)\s+CC0'){
        $sourceByMaterial[$Matches[1]]=@{Id=$Matches[2];Url=$Matches[3]}
    }
}
$rows=foreach($row in Import-Csv -LiteralPath $GeometryCsv){
    $material=$row.material
    $physical=$scannedByMaterial.ContainsKey($material)
    $out=[ordered]@{}
    foreach($column in @('map','material','vertices','triangles','invalid','degenerate','reversed','unmapped','area_m2')){$out[$column]=$row.$column}
    $out.source_type=if($material -eq 'white'){'self-made constant'}else{'CC0 scanned set'}
    $out.asset_id=if($material -eq 'white'){'makeWhiteTexture'}else{$sourceByMaterial[$material].Id}
    $out.source_url=if($material -eq 'white'){''}else{$sourceByMaterial[$material].Url}
    $out.license=if($material -eq 'white'){'project code'}else{'CC0-1.0'}
    foreach($channel in @('color','normal','rough','ao')){
        $relative="assets/pbr/$material/$channel.jpg"
        $out[$channel+'_path']=''
        $out[$channel+'_resolution']=''
        if($material -ne 'white'){
            if($channel -eq 'ao' -and !(Test-Path -LiteralPath (Join-Path $repoRoot $relative))){
                $out[$channel+'_resolution']='absent; normal alpha defaults to 1'
                continue
            }
            $image=[System.Drawing.Image]::FromFile((Join-Path $repoRoot $relative))
            try {$out[$channel+'_path']=$relative;$out[$channel+'_resolution']="$($image.Width)x$($image.Height)"} finally {$image.Dispose()}
        }
    }
    $out.runtime_resolution=if($material -eq 'white'){'1x1'}elseif($physical){'LOW 512; MEDIUM+ 1024; budget may select coarser mips'}else{'1024x1024 (all tiers)'}
    $out.runtime_layout=if($material -eq 'white'){'RGBA8 white; no normal/roughness'}elseif($physical){'sRGB BC1 albedo; linear BC5 normal; linear BC1 ORM; full mip chains; GGX'}else{'sRGB RGBA8 albedo; linear RGBA8 normal with optional AO in alpha; linear R8 roughness; mipmapped'}
    $out.fallback=if($material -eq 'white'){'constant white'}elseif($physical){'512px JPG/PNG when DDS unsupported or MW4_NODDS; coarser under budget pressure'}else{'procedural 512x512 when missing/invalid or MW4_NOPBR'}
    $out.orm_path=if($physical){"assets/pbr/$material/orm.dds"}else{''}
    $out.uv_scale=if($physical -and $descriptors[$material].WorldUV){"$($descriptors[$material].Repeat)m world projection; hashed multi-scale blend"}else{'per primitive uvWorld; mesh UVs'}
    $out.known_gap=switch($material){
        'ground' {'Ground079S reused for soil, dunes and bushes; no leaf atlas'}
        'asphalt' {'Asphalt026C also used as packed dirt road'}
        'concrete' {'Concrete036 reused for plaster, rock and masonry'}
        'metal' {'MetalPlates001 reused for painted metal, water and glass'}
        'wood' {'Planks023A reused for tree trunks; no bark set'}
        'sand' {'Fabric066 is canvas; material name does not mean actual sand'}
        'white' {'Flat vertex tint/emissive; palm fronds have no foliage texture'}
    }
    if($physical){$out.known_gap=if([int]$row.triangles -gt 0){'Physical material assigned; geometry/UV/silhouette visual review required'}else{'Available material; unused on this map'}}
    [pscustomobject]$out
}
$rows | Export-Csv -LiteralPath $OutFile -NoTypeInformation -Encoding UTF8
Write-Output "Material audit: $(@($rows).Count) map/material rows -> $OutFile"
