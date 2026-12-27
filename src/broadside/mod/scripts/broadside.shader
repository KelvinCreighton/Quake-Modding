// Broadside. The pictures are made by src/broadside/tools/make_assets.py

textures/broadside/sky
{
	qer_editorimage env/broadside_ft.jpg
	surfaceparm noimpact
	surfaceparm nolightmap
	surfaceparm sky
	q3map_lightRGB .62 .56 .72
	q3map_skyLight 105 3
	q3map_sun 1 .72 .44 165 64 27
	skyparms env/broadside 768 -
	{
		map textures/broadside/clouds.tga
		blendFunc GL_SRC_ALPHA GL_ONE_MINUS_SRC_ALPHA
		tcMod scale 2 2
		tcMod scroll 0 -.035
	}
	{
		map textures/broadside/clouds.tga
		blendFunc GL_SRC_ALPHA GL_ONE_MINUS_SRC_ALPHA
		tcMod scale 3.4 3.4
		tcMod scroll .004 -.06
	}
}

textures/broadside/sea
{
	q3map_bounceScale 0
	qer_editorimage textures/broadside/sea.tga
	qer_trans .6
	surfaceparm trans
	surfaceparm water
	surfaceparm nolightmap
	surfaceparm nomarks
	surfaceparm nonsolid
	cull none
	tesssize 384
	{
		map textures/broadside/sea.tga
		blendFunc GL_SRC_ALPHA GL_ONE_MINUS_SRC_ALPHA
		alphaGen const .80
		rgbGen identity
		tcMod scroll 0 .625
	}
	{
		map textures/broadside/sea.tga
		blendFunc GL_DST_COLOR GL_SRC_COLOR
		rgbGen const ( .92 .92 .92 )
		tcMod scale .43 .43
		tcMod scroll .012 .27
	}
	{
		map textures/broadside/glint.tga
		blendFunc GL_ONE GL_ONE
		rgbGen wave sin .55 .15 0 .3
		tcMod scale .8 .8
		tcMod scroll -.02 .5
	}
	{
		map textures/broadside/foam.tga
		blendFunc GL_SRC_ALPHA GL_ONE_MINUS_SRC_ALPHA
		rgbGen identity
		tcMod scale .52 .52
		tcMod scroll 0 .325
	}
	{
		map textures/broadside/white.tga
		blendFunc GL_SRC_ALPHA GL_ONE_MINUS_SRC_ALPHA
		rgbGen const ( .86 .60 .46 )
		alphaGen portal 5200
	}
	{
		map textures/broadside/white.tga
		blendFunc GL_DST_COLOR GL_ZERO
		rgbGen entity
	}
}

textures/broadside/seavol
{
	q3map_bounceScale 0
	qer_trans .4
	surfaceparm trans
	surfaceparm water
	surfaceparm nodraw
	surfaceparm nolightmap
	surfaceparm nomarks
	surfaceparm nonsolid
}

textures/broadside/deep
{
	q3map_bounceScale 0
	surfaceparm nolightmap
	surfaceparm nomarks
	{
		map textures/broadside/deep.tga
		rgbGen identity
	}
}

textures/broadside/climb
{
	qer_trans .4
	surfaceparm nodraw
	surfaceparm playerclip
	surfaceparm ladder
	surfaceparm nomarks
	surfaceparm nolightmap
	surfaceparm trans
	surfaceparm noimpact
}

textures/broadside/clip
{
	qer_trans .4
	surfaceparm nodraw
	surfaceparm playerclip
	surfaceparm nomarks
	surfaceparm nolightmap
	surfaceparm trans
	surfaceparm noimpact
}

textures/broadside/net
{
	surfaceparm nonsolid
	surfaceparm trans
	surfaceparm nomarks
	cull none
	q3map_alphashadow
	nopicmip
	{
		map textures/broadside/net.tga
		alphaFunc GE128
		depthWrite
		rgbGen identity
	}
	{
		map $lightmap
		blendFunc GL_DST_COLOR GL_ZERO
		depthFunc equal
		rgbGen identity
	}
	{
		map textures/broadside/white.tga
		blendFunc GL_DST_COLOR GL_ZERO
		rgbGen entity
		depthFunc equal
	}
}

textures/broadside/grate
{
	surfaceparm trans
	surfaceparm nomarks
	cull none
	q3map_alphashadow
	nopicmip
	{
		map textures/broadside/grate.tga
		alphaFunc GE128
		depthWrite
		rgbGen identity
	}
	{
		map $lightmap
		blendFunc GL_DST_COLOR GL_ZERO
		depthFunc equal
		rgbGen identity
	}
	{
		map textures/broadside/white.tga
		blendFunc GL_DST_COLOR GL_ZERO
		rgbGen entity
		depthFunc equal
	}
}

textures/broadside/sail_a
{
	surfaceparm nonsolid
	surfaceparm trans
	surfaceparm nomarks
	cull none
	q3map_alphashadow
	nopicmip
	q3map_lightmapSampleOffset 4
	deformVertexes wave 160 sin 0 4 0 .35
	{
		map textures/broadside/sail_a.tga
		alphaFunc GE128
		depthWrite
		rgbGen identity
	}
	{
		map $lightmap
		blendFunc GL_DST_COLOR GL_ZERO
		depthFunc equal
		rgbGen identity
	}
	{
		map textures/broadside/white.tga
		blendFunc GL_DST_COLOR GL_ZERO
		rgbGen entity
		depthFunc equal
	}
}

textures/broadside/sail_b
{
	surfaceparm nonsolid
	surfaceparm trans
	surfaceparm nomarks
	cull none
	q3map_alphashadow
	nopicmip
	q3map_lightmapSampleOffset 4
	deformVertexes wave 160 sin 0 4 0 .35
	{
		map textures/broadside/sail_b.tga
		alphaFunc GE128
		depthWrite
		rgbGen identity
	}
	{
		map $lightmap
		blendFunc GL_DST_COLOR GL_ZERO
		depthFunc equal
		rgbGen identity
	}
	{
		map textures/broadside/white.tga
		blendFunc GL_DST_COLOR GL_ZERO
		rgbGen entity
		depthFunc equal
	}
}

textures/broadside/sailskull_a
{
	surfaceparm nonsolid
	surfaceparm trans
	surfaceparm nomarks
	cull none
	q3map_alphashadow
	nopicmip
	q3map_lightmapSampleOffset 4
	deformVertexes wave 160 sin 0 4 0 .35
	{
		map textures/broadside/sailskull_a.tga
		alphaFunc GE128
		depthWrite
		rgbGen identity
	}
	{
		map $lightmap
		blendFunc GL_DST_COLOR GL_ZERO
		depthFunc equal
		rgbGen identity
	}
	{
		map textures/broadside/white.tga
		blendFunc GL_DST_COLOR GL_ZERO
		rgbGen entity
		depthFunc equal
	}
}

textures/broadside/sailskull_b
{
	surfaceparm nonsolid
	surfaceparm trans
	surfaceparm nomarks
	cull none
	q3map_alphashadow
	nopicmip
	q3map_lightmapSampleOffset 4
	deformVertexes wave 160 sin 0 4 0 .35
	{
		map textures/broadside/sailskull_b.tga
		alphaFunc GE128
		depthWrite
		rgbGen identity
	}
	{
		map $lightmap
		blendFunc GL_DST_COLOR GL_ZERO
		depthFunc equal
		rgbGen identity
	}
	{
		map textures/broadside/white.tga
		blendFunc GL_DST_COLOR GL_ZERO
		rgbGen entity
		depthFunc equal
	}
}

textures/broadside/flag_a
{
	surfaceparm nonsolid
	surfaceparm trans
	surfaceparm nomarks
	surfaceparm nolightmap
	cull none
	deformVertexes wave 90 sin 0 7 0 1.1
	deformVertexes wave 210 sin 0 4 .3 .7
	{
		map textures/broadside/flag_a.tga
		rgbGen const ( .85 .80 .78 )
	}
	{
		map textures/broadside/white.tga
		blendFunc GL_DST_COLOR GL_ZERO
		rgbGen entity
		depthFunc equal
	}
}

textures/broadside/flag_b
{
	surfaceparm nonsolid
	surfaceparm trans
	surfaceparm nomarks
	surfaceparm nolightmap
	cull none
	deformVertexes wave 90 sin 0 7 0 1.1
	deformVertexes wave 210 sin 0 4 .3 .7
	{
		map textures/broadside/flag_b.tga
		rgbGen const ( .85 .80 .78 )
	}
	{
		map textures/broadside/white.tga
		blendFunc GL_DST_COLOR GL_ZERO
		rgbGen entity
		depthFunc equal
	}
}

textures/broadside/window
{
	surfaceparm trans
	surfaceparm nomarks
	q3map_lightimage textures/broadside/window.tga
	q3map_surfacelight 260
	surfaceparm nolightmap
	{
		map textures/broadside/window.tga
		blendFunc GL_SRC_ALPHA GL_ONE_MINUS_SRC_ALPHA
		depthWrite
		rgbGen identity
	}
}

textures/broadside/ropes
{
	surfaceparm nonsolid
	surfaceparm nomarks
	{
		map textures/broadside/rope.tga
		rgbGen identity
	}
	{
		map $lightmap
		blendFunc GL_DST_COLOR GL_ZERO
		rgbGen identity
	}
	{
		map textures/broadside/white.tga
		blendFunc GL_DST_COLOR GL_ZERO
		rgbGen entity
		depthFunc equal
	}
}

broadside/carriage
{
	{
		map textures/broadside/trim_a.tga
		rgbGen lightingDiffuse
	}
}

broadside/cannon
{
	{
		map textures/broadside/iron.tga
		rgbGen lightingDiffuse
	}
	{
		map textures/broadside/shine.tga
		blendFunc GL_ONE GL_ONE
		tcGen environment
		rgbGen lightingDiffuse
	}
}

broadside/gunwood
{
	{
		map textures/broadside/mast.tga
		rgbGen lightingDiffuse
	}
}

broadside/brassgun
{
	{
		map textures/broadside/brass.tga
		rgbGen lightingDiffuse
	}
	{
		map textures/broadside/shine.tga
		blendFunc GL_ONE GL_ONE
		tcGen environment
		rgbGen lightingDiffuse
	}
}

broadside/steel
{
	{
		map textures/broadside/steel.tga
		rgbGen lightingDiffuse
	}
	{
		map textures/broadside/shine.tga
		blendFunc GL_ONE GL_ONE
		tcGen environment
		rgbGen lightingDiffuse
	}
}

broadside/rust
{
	{
		map textures/broadside/rust.tga
		rgbGen lightingDiffuse
	}
}

broadside/kegwood
{
	{
		map textures/broadside/trim_a.tga
		rgbGen lightingDiffuse
	}
}

broadside/beam
{
	{
		map textures/broadside/beam.tga
		rgbGen lightingDiffuse
	}
}

broadside/ironv
{
	{
		map textures/broadside/iron.tga
		rgbGen lightingDiffuse
	}
}

broadside/ropev
{
	{
		map textures/broadside/rope.tga
		rgbGen lightingDiffuse
	}
}

broadside/shark
{
	{
		map textures/broadside/shark.tga
		rgbGen lightingDiffuse
	}
}

broadside/cratev
{
	{
		map textures/broadside/crate.tga
		rgbGen lightingDiffuse
	}
}

broadside/sharkfin
{
	cull none
	{
		map textures/broadside/shark.tga
		rgbGen lightingDiffuse
	}
}

broadside/black
{
	{
		map textures/broadside/black.tga
	}
}

broadside/barrelwood
{
	{
		map textures/broadside/wall.tga
		rgbGen lightingDiffuse
	}
}

broadside/goldheap
{
	{
		map textures/broadside/gold.tga
		rgbGen lightingDiffuse
	}
	{
		map textures/broadside/shine.tga
		blendFunc GL_ONE GL_ONE
		tcGen environment
		rgbGen lightingDiffuse
	}
}

broadside/gold
{
	{
		map textures/broadside/brass.tga
		rgbGen lightingDiffuse
	}
	{
		map textures/broadside/shine.tga
		blendFunc GL_ONE GL_ONE
		tcGen environment
		rgbGen lightingDiffuse
	}
}

broadside/bone
{
	{
		map textures/broadside/bone.tga
		rgbGen lightingDiffuse
	}
}

broadside/iron
{
	{
		map textures/broadside/iron.tga
		rgbGen lightingDiffuse
	}
}

broadside/rope
{
	{
		map textures/broadside/rope.tga
		rgbGen lightingDiffuse
	}
}

broadside/crate
{
	{
		map textures/broadside/crate.tga
		rgbGen lightingDiffuse
	}
}

broadside/map_barrelwood
{
	q3map_nolightmap
	surfaceparm pointlight
	{
		map textures/broadside/wall.tga
		rgbGen exactVertex
	}
}

broadside/map_iron
{
	q3map_nolightmap
	surfaceparm pointlight
	{
		map textures/broadside/iron.tga
		rgbGen exactVertex
	}
	{
		map textures/broadside/white.tga
		blendFunc GL_DST_COLOR GL_ZERO
		rgbGen entity
		depthFunc equal
	}
}

broadside/map_rope
{
	q3map_nolightmap
	surfaceparm pointlight
	{
		map textures/broadside/rope.tga
		rgbGen exactVertex
	}
}

broadside/map_beam
{
	q3map_nolightmap
	surfaceparm pointlight
	{
		map textures/broadside/beam.tga
		rgbGen exactVertex
	}
}

broadside/map_bone
{
	q3map_nolightmap
	surfaceparm pointlight
	{
		map textures/broadside/bone.tga
		rgbGen exactVertex
	}
	{
		map textures/broadside/white.tga
		blendFunc GL_DST_COLOR GL_ZERO
		rgbGen entity
		depthFunc equal
	}
}

broadside/map_goldheap
{
	q3map_nolightmap
	surfaceparm pointlight
	{
		map textures/broadside/gold.tga
		rgbGen exactVertex
	}
	{
		map textures/broadside/shine.tga
		blendFunc GL_ONE GL_ONE
		tcGen environment
		rgbGen exactVertex
	}
	{
		map textures/broadside/white.tga
		blendFunc GL_DST_COLOR GL_ZERO
		rgbGen entity
		depthFunc equal
	}
}

broadside/map_gold
{
	q3map_nolightmap
	surfaceparm pointlight
	{
		map textures/broadside/brass.tga
		rgbGen exactVertex
	}
	{
		map textures/broadside/shine.tga
		blendFunc GL_ONE GL_ONE
		tcGen environment
		rgbGen exactVertex
	}
	{
		map textures/broadside/white.tga
		blendFunc GL_DST_COLOR GL_ZERO
		rgbGen entity
		depthFunc equal
	}
}

broadside/map_gunwood
{
	q3map_nolightmap
	surfaceparm pointlight
	{
		map textures/broadside/mast.tga
		rgbGen exactVertex
	}
	{
		map textures/broadside/white.tga
		blendFunc GL_DST_COLOR GL_ZERO
		rgbGen entity
		depthFunc equal
	}
}

broadside/map_brassgun
{
	q3map_nolightmap
	surfaceparm pointlight
	{
		map textures/broadside/brass.tga
		rgbGen exactVertex
	}
	{
		map textures/broadside/shine.tga
		blendFunc GL_ONE GL_ONE
		tcGen environment
		rgbGen exactVertex
	}
	{
		map textures/broadside/white.tga
		blendFunc GL_DST_COLOR GL_ZERO
		rgbGen entity
		depthFunc equal
	}
}

broadside/map_crate
{
	q3map_nolightmap
	surfaceparm pointlight
	{
		map textures/broadside/crate.tga
		rgbGen exactVertex
	}
}

broadside/candle
{
	{
		map textures/broadside/white.tga
		rgbGen const ( 1 .8 .45 )
	}
}

broadside/ember
{
	{
		map textures/broadside/white.tga
		rgbGen const ( 1 .35 .1 )
	}
}

broadside/isle_jungle
{
	{
		map textures/broadside/jungle.tga
		rgbGen lightingDiffuse
		tcMod scale 5 5
	}
	{
		map textures/broadside/white.tga
		blendFunc GL_SRC_ALPHA GL_ONE_MINUS_SRC_ALPHA
		rgbGen const ( .86 .60 .46 )
		alphaGen portal 5600
	}
}

broadside/isle_sand
{
	{
		map textures/broadside/sand.tga
		rgbGen lightingDiffuse
		tcMod scale 5 5
	}
	{
		map textures/broadside/white.tga
		blendFunc GL_SRC_ALPHA GL_ONE_MINUS_SRC_ALPHA
		rgbGen const ( .86 .60 .46 )
		alphaGen portal 5600
	}
}

broadside/isle_trunk
{
	{
		map textures/broadside/beam.tga
		rgbGen lightingDiffuse
		tcMod scale 5 5
	}
	{
		map textures/broadside/white.tga
		blendFunc GL_SRC_ALPHA GL_ONE_MINUS_SRC_ALPHA
		rgbGen const ( .86 .60 .46 )
		alphaGen portal 5600
	}
}

broadside/isle_rock
{
	{
		map textures/broadside/rock.tga
		rgbGen lightingDiffuse
		tcMod scale 5 5
	}
	{
		map textures/broadside/white.tga
		blendFunc GL_SRC_ALPHA GL_ONE_MINUS_SRC_ALPHA
		rgbGen const ( .86 .60 .46 )
		alphaGen portal 5600
	}
}

broadside/isle_palm
{
	cull none
	{
		map textures/broadside/palm.tga
		alphaFunc GE128
		depthWrite
		rgbGen lightingDiffuse
	}
	{
		map textures/broadside/palm.tga
		alphaFunc GE128
		blendFunc GL_ONE GL_ONE
		depthFunc equal
		rgbGen const ( .22 .13 .10 )
	}
}

broadside/glow
{
	cull none
	{
		map textures/broadside/glow.tga
		blendFunc GL_ONE GL_ONE
		rgbGen vertex
		
	}
}

broadside/puff
{
	cull none
	{
		map textures/broadside/puff.tga
		blendFunc GL_SRC_ALPHA GL_ONE_MINUS_SRC_ALPHA
		rgbGen vertex
		alphaGen vertex
	}
}

broadside/splash
{
	cull none
	{
		map textures/broadside/splash.tga
		blendFunc GL_SRC_ALPHA GL_ONE_MINUS_SRC_ALPHA
		rgbGen vertex
		alphaGen vertex
	}
}

broadside/gull
{
	cull none
	{
		map textures/broadside/gull.tga
		blendFunc GL_SRC_ALPHA GL_ONE_MINUS_SRC_ALPHA
		rgbGen vertex
		alphaGen vertex
	}
}

broadside/wake
{
	cull none
	polygonOffset
	{
		map textures/broadside/wake.tga
		blendFunc GL_SRC_ALPHA GL_ONE_MINUS_SRC_ALPHA
		rgbGen vertex
		alphaGen vertex
		tcMod scroll .9 0
	}
}

broadside/ballhole
{
	cull none
	polygonOffset
	{
		map textures/broadside/ballhole.tga
		blendFunc GL_SRC_ALPHA GL_ONE_MINUS_SRC_ALPHA
		rgbGen vertex
		alphaGen vertex
	}
}

broadside/line
{
	cull none
	{
		map textures/broadside/rope.tga
		blendFunc GL_SRC_ALPHA GL_ONE_MINUS_SRC_ALPHA
		rgbGen vertex
		alphaGen vertex
	}
}

broadside/white
{
	cull none
	{
		map textures/broadside/white.tga
		blendFunc GL_SRC_ALPHA GL_ONE_MINUS_SRC_ALPHA
		rgbGen vertex
		alphaGen vertex
	}
}

broadside/feather
{
	cull none
	{
		map textures/broadside/feather.tga
		blendFunc GL_SRC_ALPHA GL_ONE_MINUS_SRC_ALPHA
		rgbGen vertex
		alphaGen vertex
	}
}

textures/broadside/nodrawns
{
	surfaceparm nodraw
	surfaceparm nonsolid
	surfaceparm trans
	surfaceparm nomarks
	surfaceparm nolightmap
}

// the second time around: other guns, the treasure map, the kraken
broadside/smoketrail
{
	cull none
	{
		map textures/broadside/smoketrail.tga
		blendFunc GL_SRC_ALPHA GL_ONE_MINUS_SRC_ALPHA
		rgbGen vertex
		alphaGen vertex
	}
}

broadside/sail_a
{
	cull none
	{
		map textures/broadside/sail_a.tga
		alphaFunc GE128
		depthWrite
		rgbGen vertex
	}
}

broadside/sail_b
{
	cull none
	{
		map textures/broadside/sailskull_b.tga
		alphaFunc GE128
		depthWrite
		rgbGen vertex
	}
}

broadside/powder
{
	cull none
	polygonOffset
	{
		map textures/broadside/powder.tga
		blendFunc GL_SRC_ALPHA GL_ONE_MINUS_SRC_ALPHA
		rgbGen vertex
		alphaGen vertex
	}
}

broadside/slime
{
	polygonOffset
	{
		clampmap textures/broadside/slime.tga
		blendFunc GL_SRC_ALPHA GL_ONE_MINUS_SRC_ALPHA
		rgbGen vertex
		alphaGen vertex
	}
}

broadside/cross
{
	cull none
	polygonOffset
	nopicmip
	{
		clampmap textures/broadside/cross.tga
		blendFunc GL_SRC_ALPHA GL_ONE_MINUS_SRC_ALPHA
		rgbGen vertex
		alphaGen vertex
	}
}

broadside/dot
{
	nopicmip
	{
		clampmap textures/broadside/dot.tga
		blendFunc GL_SRC_ALPHA GL_ONE_MINUS_SRC_ALPHA
		rgbGen vertex
		alphaGen vertex
	}
}

broadside/parchment
{
	nopicmip
	{
		clampmap textures/broadside/parchment.tga
		blendFunc GL_SRC_ALPHA GL_ONE_MINUS_SRC_ALPHA
		rgbGen vertex
		alphaGen vertex
	}
}

broadside/parchmentv
{
	cull none
	nopicmip
	{
		clampmap textures/broadside/parchment.tga
		alphaFunc GE128
		depthWrite
		rgbGen lightingDiffuse
	}
}

broadside/darkwater
{
	cull none
	{
		clampmap textures/broadside/darkwater.tga
		blendFunc GL_SRC_ALPHA GL_ONE_MINUS_SRC_ALPHA
		rgbGen identity
		alphaGen vertex
	}
}

broadside/krakeneye
{
	cull none
	{
		clampmap textures/broadside/krakeneye.tga
		blendFunc GL_ONE GL_ONE
		rgbGen vertex
	}
}

broadside/tentacle
{
	{
		map textures/broadside/tentacle.tga
		rgbGen lightingDiffuse
	}
	{
		map textures/broadside/shine.tga
		blendFunc GL_ONE GL_ONE
		tcGen environment
		rgbGen lightingDiffuse
	}
}

broadside/tentaclebig
{
	cull none
	{
		map textures/broadside/tentacle.tga
		rgbGen lightingDiffuse
	}
	{
		map textures/broadside/shine.tga
		blendFunc GL_ONE GL_ONE
		tcGen environment
		rgbGen lightingDiffuse
	}
}

broadside/sucker
{
	{
		map textures/broadside/sucker.tga
		rgbGen lightingDiffuse
	}
}

broadside/gullet
{
	cull none
	{
		map textures/broadside/gullet.tga
		rgbGen lightingDiffuse
		tcMod stretch sin 1 .02 0 .4
	}
}

broadside/gulletv
{
	{
		map textures/broadside/sucker.tga
		rgbGen lightingDiffuse
	}
}

broadside/redbarrel
{
	{
		map textures/broadside/redbarrel.tga
		rgbGen lightingDiffuse
	}
}

broadside/redflat
{
	{
		map textures/broadside/red.tga
		rgbGen lightingDiffuse
	}
}

broadside/ragv
{
	{
		map textures/broadside/sack.tga
		rgbGen lightingDiffuse
	}
}

broadside/steelflat
{
	cull none
	{
		map textures/broadside/steel.tga
		rgbGen lightingDiffuse
	}
	{
		map textures/broadside/shine.tga
		blendFunc GL_ONE GL_ONE
		tcGen environment
		rgbGen lightingDiffuse
	}
}

broadside/oldbone
{
	{
		map textures/broadside/oldbone.tga
		rgbGen lightingDiffuse
	}
}

broadside/rag
{
	cull none
	{
		map textures/broadside/rag.tga
		alphaFunc GE128
		depthWrite
		rgbGen lightingDiffuse
	}
}

broadside/bandana
{
	cull none
	{
		map textures/broadside/bandana.tga
		rgbGen lightingDiffuse
	}
}

broadside/map_isle_palm
{
	q3map_nolightmap
	surfaceparm pointlight
	surfaceparm trans
	cull none
	{
		map textures/broadside/palm.tga
		alphaFunc GE128
		depthWrite
		rgbGen exactVertex
	}
}

textures/broadside/i_sand
{
	qer_editorimage textures/broadside/sand.tga
	q3map_nonPlanar
	q3map_shadeAngle 100
	q3map_lightmapSampleSize 32
	{
		map $lightmap
		rgbGen identity
	}
	{
		map textures/broadside/sand.tga
		blendFunc GL_DST_COLOR GL_ZERO
		rgbGen identity
	}
}

textures/broadside/i_grass
{
	qer_editorimage textures/broadside/i_grass.tga
	q3map_nonPlanar
	q3map_shadeAngle 100
	q3map_lightmapSampleSize 32
	{
		map $lightmap
		rgbGen identity
	}
	{
		map textures/broadside/i_grass.tga
		blendFunc GL_DST_COLOR GL_ZERO
		rgbGen identity
	}
}

textures/broadside/i_rock
{
	qer_editorimage textures/broadside/i_rock.tga
	q3map_nonPlanar
	q3map_shadeAngle 100
	q3map_lightmapSampleSize 32
	{
		map $lightmap
		rgbGen identity
	}
	{
		map textures/broadside/i_rock.tga
		blendFunc GL_DST_COLOR GL_ZERO
		rgbGen identity
	}
}

// the roof of the hut
textures/broadside/i_thatch
{
	q3map_nonPlanar
	q3map_shadeAngle 60
	{
		map $lightmap
		rgbGen identity
	}
	{
		map textures/broadside/i_thatch.tga
		blendFunc GL_DST_COLOR GL_ZERO
		rgbGen identity
	}
}

// a fire (two of these, crossed)
textures/broadside/i_flame
{
	qer_editorimage textures/broadside/i_flame1.tga
	surfaceparm nonsolid
	surfaceparm trans
	surfaceparm nomarks
	surfaceparm nolightmap
	cull none
	nopicmip
	{
		animMap 11 textures/broadside/i_flame1.tga textures/broadside/i_flame2.tga textures/broadside/i_flame3.tga textures/broadside/i_flame4.tga textures/broadside/i_flame5.tga textures/broadside/i_flame6.tga textures/broadside/i_flame7.tga textures/broadside/i_flame8.tga
		blendFunc GL_ONE GL_ONE
		rgbGen wave noise .9 .15 0 6
	}
}

// the rock an island stands on. Further down it's as dark as the sea (z is the picture's height)
textures/broadside/i_reef
{
	qer_editorimage textures/broadside/rock.tga
	q3map_nonPlanar
	q3map_shadeAngle 60
	q3map_lightmapSampleSize 64
	{
		map $lightmap
		rgbGen identity
	}
	{
		map textures/broadside/rock.tga
		blendFunc GL_DST_COLOR GL_ZERO
		rgbGen identity
	}
	{
		clampmap textures/broadside/depth.tga
		blendFunc GL_SRC_ALPHA GL_ONE_MINUS_SRC_ALPHA
		rgbGen identity
		tcGen vector ( 0 0 0 ) ( 0 0 -0.0007 )
	}
}

// The drowned dead: a dim body you see through, their skin on it, and a cold rim

broadside/ghost_bones
{
	{
		map textures/broadside/ghost.tga
		blendFunc GL_SRC_ALPHA GL_ONE_MINUS_SRC_ALPHA
		rgbGen const ( .03 .13 .12 )
		alphaGen entity
		depthWrite
	}
	{
		map models/players/bones/stiff.tga
		blendFunc GL_ONE GL_ONE
		rgbGen entity
		depthFunc equal
	}
	{
		map textures/broadside/ghostrim.tga
		blendFunc GL_ONE GL_ONE
		rgbGen entity
		tcGen environment
		depthFunc equal
	}
}

broadside/ghost_biker
{
	{
		map textures/broadside/ghost.tga
		blendFunc GL_SRC_ALPHA GL_ONE_MINUS_SRC_ALPHA
		rgbGen const ( .03 .13 .12 )
		alphaGen entity
		depthWrite
	}
	{
		map models/players/biker/cadaver.tga
		blendFunc GL_ONE GL_ONE
		rgbGen entity
		depthFunc equal
	}
	{
		map textures/broadside/ghostrim.tga
		blendFunc GL_ONE GL_ONE
		rgbGen entity
		tcGen environment
		depthFunc equal
	}
}

broadside/ghost_biker_h
{
	{
		map textures/broadside/ghost.tga
		blendFunc GL_SRC_ALPHA GL_ONE_MINUS_SRC_ALPHA
		rgbGen const ( .03 .13 .12 )
		alphaGen entity
		depthWrite
	}
	{
		map models/players/biker/cadaver_h.tga
		blendFunc GL_ONE GL_ONE
		rgbGen entity
		depthFunc equal
	}
	{
		map textures/broadside/ghostrim.tga
		blendFunc GL_ONE GL_ONE
		rgbGen entity
		tcGen environment
		depthFunc equal
	}
}

broadside/ghost_ranger
{
	{
		map textures/broadside/ghost.tga
		blendFunc GL_SRC_ALPHA GL_ONE_MINUS_SRC_ALPHA
		rgbGen const ( .03 .13 .12 )
		alphaGen entity
		depthWrite
	}
	{
		map models/players/ranger/wrack.tga
		blendFunc GL_ONE GL_ONE
		rgbGen entity
		depthFunc equal
	}
	{
		map textures/broadside/ghostrim.tga
		blendFunc GL_ONE GL_ONE
		rgbGen entity
		tcGen environment
		depthFunc equal
	}
}

broadside/ghost_ranger_h
{
	{
		map textures/broadside/ghost.tga
		blendFunc GL_SRC_ALPHA GL_ONE_MINUS_SRC_ALPHA
		rgbGen const ( .03 .13 .12 )
		alphaGen entity
		depthWrite
	}
	{
		map models/players/ranger/wrack_h.tga
		blendFunc GL_ONE GL_ONE
		rgbGen entity
		depthFunc equal
	}
	{
		map textures/broadside/ghostrim.tga
		blendFunc GL_ONE GL_ONE
		rgbGen entity
		tcGen environment
		depthFunc equal
	}
}

broadside/ghosthat
{
	cull none
	{
		map textures/broadside/ghost.tga
		blendFunc GL_SRC_ALPHA GL_ONE_MINUS_SRC_ALPHA
		rgbGen const ( .03 .13 .12 )
		alphaGen entity
		depthWrite
	}
	{
		map textures/broadside/ghost.tga
		blendFunc GL_ONE GL_ONE
		rgbGen entity
		depthFunc equal
	}
	{
		map textures/broadside/ghostrim.tga
		blendFunc GL_ONE GL_ONE
		rgbGen entity
		tcGen environment
		depthFunc equal
	}
}

broadside/ghoststeel
{
	cull none
	{
		map textures/broadside/ghost.tga
		blendFunc GL_SRC_ALPHA GL_ONE_MINUS_SRC_ALPHA
		rgbGen const ( .03 .13 .12 )
		alphaGen entity
		depthWrite
	}
	{
		map textures/broadside/ghost.tga
		blendFunc GL_ONE GL_ONE
		rgbGen entity
		depthFunc equal
	}
	{
		map textures/broadside/ghostrim.tga
		blendFunc GL_ONE GL_ONE
		rgbGen entity
		tcGen environment
		depthFunc equal
	}
}

broadside/undead_bones
{
	{
		map models/players/bones/stiff.tga
		rgbGen lightingDiffuse
	}
	{
		map textures/broadside/ghost.tga
		blendFunc GL_DST_COLOR GL_SRC_COLOR
		rgbGen const ( .82 1 .74 )
	}
	{
		map textures/broadside/ghostrim.tga
		blendFunc GL_ONE GL_ONE
		rgbGen const ( .3 .42 .36 )
		tcGen environment
	}
}

broadside/undead_biker
{
	{
		map models/players/biker/cadaver.tga
		rgbGen lightingDiffuse
	}
	{
		map textures/broadside/ghost.tga
		blendFunc GL_DST_COLOR GL_SRC_COLOR
		rgbGen const ( .82 1 .74 )
	}
	{
		map textures/broadside/ghostrim.tga
		blendFunc GL_ONE GL_ONE
		rgbGen const ( .3 .42 .36 )
		tcGen environment
	}
}

broadside/undead_biker_h
{
	{
		map models/players/biker/cadaver_h.tga
		rgbGen lightingDiffuse
	}
	{
		map textures/broadside/ghost.tga
		blendFunc GL_DST_COLOR GL_SRC_COLOR
		rgbGen const ( .82 1 .74 )
	}
	{
		map textures/broadside/ghostrim.tga
		blendFunc GL_ONE GL_ONE
		rgbGen const ( .3 .42 .36 )
		tcGen environment
	}
}

broadside/undead_ranger
{
	{
		map models/players/ranger/wrack.tga
		rgbGen lightingDiffuse
	}
	{
		map textures/broadside/ghost.tga
		blendFunc GL_DST_COLOR GL_SRC_COLOR
		rgbGen const ( .82 1 .74 )
	}
	{
		map textures/broadside/ghostrim.tga
		blendFunc GL_ONE GL_ONE
		rgbGen const ( .3 .42 .36 )
		tcGen environment
	}
}

broadside/undead_ranger_h
{
	{
		map models/players/ranger/wrack_h.tga
		rgbGen lightingDiffuse
	}
	{
		map textures/broadside/ghost.tga
		blendFunc GL_DST_COLOR GL_SRC_COLOR
		rgbGen const ( .82 1 .74 )
	}
	{
		map textures/broadside/ghostrim.tga
		blendFunc GL_ONE GL_ONE
		rgbGen const ( .3 .42 .36 )
		tcGen environment
	}
}

broadside/undead_hat
{
	cull none
	{
		map textures/broadside/ghost.tga
		rgbGen const ( .2 .15 .11 )
	}
	{
		map textures/broadside/ghostrim.tga
		blendFunc GL_ONE GL_ONE
		rgbGen const ( .3 .34 .36 )
		tcGen environment
	}
}

broadside/undead_steel
{
	cull none
	{
		map textures/broadside/rust.tga
		rgbGen lightingDiffuse
	}
	{
		map textures/broadside/shine.tga
		blendFunc GL_ONE GL_ONE
		rgbGen const ( .55 .55 .55 )
		tcGen environment
	}
}

broadside/islemap
{
	nopicmip
	{
		clampmap textures/broadside/islemap.tga
		blendFunc GL_SRC_ALPHA GL_ONE_MINUS_SRC_ALPHA
		rgbGen vertex
		alphaGen vertex
	}
}

broadside/crow
{
	cull none
	{
		map textures/broadside/crow.tga
		rgbGen identity
	}
	{
		map textures/broadside/ghostrim.tga
		blendFunc GL_ONE GL_ONE
		rgbGen const ( .22 .25 .38 )
		tcGen environment
	}
}

broadside/cursefire
{
	cull none
	{
		map textures/broadside/ghost.tga
		rgbGen wave sin .8 .2 0 1.3
		tcMod scroll .3 .5
	}
	{
		map textures/broadside/white.tga
		blendFunc GL_DST_COLOR GL_ONE
		rgbGen const ( .15 1 .3 )
	}
	{
		map textures/broadside/white.tga
		blendFunc GL_ONE GL_ONE
		rgbGen const ( .05 .5 .14 )
	}
}

broadside/bolt
{
	cull none
	{
		map textures/broadside/bolt.tga
		blendFunc GL_ONE GL_ONE
		rgbGen vertex
	}
}

broadside/seafire
{
	{
		map textures/broadside/white.tga
		rgbGen const ( .05 .2 .5 )
	}
	{
		map textures/broadside/ghost.tga
		blendFunc GL_ONE GL_ONE
		rgbGen const ( .12 .32 .5 )
		tcMod scroll .4 .6
	}
	{
		map textures/broadside/ghostrim.tga
		blendFunc GL_ONE GL_ONE
		rgbGen const ( .3 .5 .6 )
		tcGen environment
	}
}

// ------------------------------------------------------------ Skull Grotto

// What the ships are made of. The last layer is how dark it is where they are (Dimmed in cg_ships.c)
textures/broadside/beam
{
	{
		map $lightmap
		rgbGen identity
	}
	{
		map textures/broadside/beam.tga
		blendFunc GL_DST_COLOR GL_ZERO
		rgbGen identity
	}
	{
		map textures/broadside/white.tga
		blendFunc GL_DST_COLOR GL_ZERO
		rgbGen entity
		depthFunc equal
	}
}

textures/broadside/ceil
{
	{
		map $lightmap
		rgbGen identity
	}
	{
		map textures/broadside/ceil.tga
		blendFunc GL_DST_COLOR GL_ZERO
		rgbGen identity
	}
	{
		map textures/broadside/white.tga
		blendFunc GL_DST_COLOR GL_ZERO
		rgbGen entity
		depthFunc equal
	}
}

textures/broadside/deck
{
	{
		map $lightmap
		rgbGen identity
	}
	{
		map textures/broadside/deck.tga
		blendFunc GL_DST_COLOR GL_ZERO
		rgbGen identity
	}
	{
		map textures/broadside/white.tga
		blendFunc GL_DST_COLOR GL_ZERO
		rgbGen entity
		depthFunc equal
	}
}

textures/broadside/hull_a
{
	{
		map $lightmap
		rgbGen identity
	}
	{
		map textures/broadside/hull_a.tga
		blendFunc GL_DST_COLOR GL_ZERO
		rgbGen identity
	}
	{
		map textures/broadside/white.tga
		blendFunc GL_DST_COLOR GL_ZERO
		rgbGen entity
		depthFunc equal
	}
}

textures/broadside/hull_b
{
	{
		map $lightmap
		rgbGen identity
	}
	{
		map textures/broadside/hull_b.tga
		blendFunc GL_DST_COLOR GL_ZERO
		rgbGen identity
	}
	{
		map textures/broadside/white.tga
		blendFunc GL_DST_COLOR GL_ZERO
		rgbGen entity
		depthFunc equal
	}
}

textures/broadside/inside
{
	{
		map $lightmap
		rgbGen identity
	}
	{
		map textures/broadside/inside.tga
		blendFunc GL_DST_COLOR GL_ZERO
		rgbGen identity
	}
	{
		map textures/broadside/white.tga
		blendFunc GL_DST_COLOR GL_ZERO
		rgbGen entity
		depthFunc equal
	}
}

textures/broadside/iron
{
	{
		map $lightmap
		rgbGen identity
	}
	{
		map textures/broadside/iron.tga
		blendFunc GL_DST_COLOR GL_ZERO
		rgbGen identity
	}
	{
		map textures/broadside/white.tga
		blendFunc GL_DST_COLOR GL_ZERO
		rgbGen entity
		depthFunc equal
	}
}

textures/broadside/keel
{
	{
		map $lightmap
		rgbGen identity
	}
	{
		map textures/broadside/keel.tga
		blendFunc GL_DST_COLOR GL_ZERO
		rgbGen identity
	}
	{
		map textures/broadside/white.tga
		blendFunc GL_DST_COLOR GL_ZERO
		rgbGen entity
		depthFunc equal
	}
}

textures/broadside/mast
{
	{
		map $lightmap
		rgbGen identity
	}
	{
		map textures/broadside/mast.tga
		blendFunc GL_DST_COLOR GL_ZERO
		rgbGen identity
	}
	{
		map textures/broadside/white.tga
		blendFunc GL_DST_COLOR GL_ZERO
		rgbGen entity
		depthFunc equal
	}
}

textures/broadside/red
{
	{
		map $lightmap
		rgbGen identity
	}
	{
		map textures/broadside/red.tga
		blendFunc GL_DST_COLOR GL_ZERO
		rgbGen identity
	}
	{
		map textures/broadside/white.tga
		blendFunc GL_DST_COLOR GL_ZERO
		rgbGen entity
		depthFunc equal
	}
}

textures/broadside/rust
{
	{
		map $lightmap
		rgbGen identity
	}
	{
		map textures/broadside/rust.tga
		blendFunc GL_DST_COLOR GL_ZERO
		rgbGen identity
	}
	{
		map textures/broadside/white.tga
		blendFunc GL_DST_COLOR GL_ZERO
		rgbGen entity
		depthFunc equal
	}
}

textures/broadside/sack
{
	{
		map $lightmap
		rgbGen identity
	}
	{
		map textures/broadside/sack.tga
		blendFunc GL_DST_COLOR GL_ZERO
		rgbGen identity
	}
	{
		map textures/broadside/white.tga
		blendFunc GL_DST_COLOR GL_ZERO
		rgbGen entity
		depthFunc equal
	}
}

textures/broadside/straw
{
	{
		map $lightmap
		rgbGen identity
	}
	{
		map textures/broadside/straw.tga
		blendFunc GL_DST_COLOR GL_ZERO
		rgbGen identity
	}
	{
		map textures/broadside/white.tga
		blendFunc GL_DST_COLOR GL_ZERO
		rgbGen entity
		depthFunc equal
	}
}

textures/broadside/trim_a
{
	{
		map $lightmap
		rgbGen identity
	}
	{
		map textures/broadside/trim_a.tga
		blendFunc GL_DST_COLOR GL_ZERO
		rgbGen identity
	}
	{
		map textures/broadside/white.tga
		blendFunc GL_DST_COLOR GL_ZERO
		rgbGen entity
		depthFunc equal
	}
}

textures/broadside/trim_b
{
	{
		map $lightmap
		rgbGen identity
	}
	{
		map textures/broadside/trim_b.tga
		blendFunc GL_DST_COLOR GL_ZERO
		rgbGen identity
	}
	{
		map textures/broadside/white.tga
		blendFunc GL_DST_COLOR GL_ZERO
		rgbGen entity
		depthFunc equal
	}
}

textures/broadside/wall
{
	{
		map $lightmap
		rgbGen identity
	}
	{
		map textures/broadside/wall.tga
		blendFunc GL_DST_COLOR GL_ZERO
		rgbGen identity
	}
	{
		map textures/broadside/white.tga
		blendFunc GL_DST_COLOR GL_ZERO
		rgbGen entity
		depthFunc equal
	}
}

textures/broadside/c_rock
{
	qer_editorimage textures/broadside/c_rock.tga
	q3map_nonPlanar
	q3map_shadeAngle 80
	q3map_lightmapSampleSize 32
	{
		map $lightmap
		rgbGen identity
	}
	{
		map textures/broadside/c_rock.tga
		blendFunc GL_DST_COLOR GL_ZERO
		rgbGen identity
	}
}

textures/broadside/c_floor
{
	qer_editorimage textures/broadside/c_floor.tga
	q3map_nonPlanar
	q3map_shadeAngle 100
	q3map_lightmapSampleSize 32
	{
		map $lightmap
		rgbGen identity
	}
	{
		map textures/broadside/c_floor.tga
		blendFunc GL_DST_COLOR GL_ZERO
		rgbGen identity
	}
}

textures/broadside/c_crystal1
{
	surfaceparm nolightmap
	surfaceparm nomarks
	{
		map textures/broadside/c_crystal1.tga
		rgbGen wave sin .82 .14 0.4 .22
	}
	{
		map textures/broadside/ghostrim.tga
		blendFunc GL_ONE GL_ONE
		rgbGen const ( .5 .5 .55 )
		tcGen environment
	}
}

textures/broadside/c_crystal2
{
	surfaceparm nolightmap
	surfaceparm nomarks
	{
		map textures/broadside/c_crystal2.tga
		rgbGen wave sin .82 .14 0.8 .22
	}
	{
		map textures/broadside/ghostrim.tga
		blendFunc GL_ONE GL_ONE
		rgbGen const ( .5 .5 .55 )
		tcGen environment
	}
}

broadside/stonev
{
	{
		map textures/broadside/c_rock.tga
		rgbGen lightingDiffuse
	}
}

broadside/map_stonev
{
	q3map_nolightmap
	surfaceparm pointlight
	{
		map textures/broadside/c_rock.tga
		rgbGen exactVertex
	}
}

broadside/shellv
{
	{
		map textures/broadside/shellv.tga
		rgbGen lightingDiffuse
	}
}

broadside/map_shellv
{
	q3map_nolightmap
	surfaceparm pointlight
	{
		map textures/broadside/shellv.tga
		rgbGen exactVertex
	}
}

broadside/shellin
{
	cull none
	{
		map textures/broadside/shellin.tga
		rgbGen lightingDiffuse
	}
}

broadside/map_shellin
{
	q3map_nolightmap
	surfaceparm pointlight
	cull none
	{
		map textures/broadside/shellin.tga
		rgbGen exactVertex
	}
}

broadside/skullrock
{
	cull none
	{
		map textures/broadside/c_skull.tga
		rgbGen lightingDiffuse
	}
}

broadside/map_skullrock
{
	q3map_nolightmap
	surfaceparm pointlight
	cull none
	{
		map textures/broadside/c_skull.tga
		rgbGen exactVertex
	}
}

broadside/cliffrock
{
	cull none
	{
		map textures/broadside/c_skull.tga
		rgbGen lightingDiffuse
	}
}

broadside/map_cliffrock
{
	q3map_nolightmap
	surfaceparm pointlight
	cull none
	{
		map textures/broadside/c_skull.tga
		rgbGen exactVertex
	}
}

broadside/crystal
{
	{
		map textures/broadside/c_crystal1.tga
		rgbGen wave sin .85 .15 0 .5
	}
	{
		map textures/broadside/ghostrim.tga
		blendFunc GL_ONE GL_ONE
		rgbGen const ( .6 .6 .6 )
		tcGen environment
	}
}

broadside/glowcap
{
	{
		map textures/broadside/c_crystal1.tga
		rgbGen wave sin .8 .2 .3 .17
	}
}

broadside/ring
{
	cull none
	{
		clampmap textures/broadside/ring.tga
		blendFunc GL_ONE GL_ONE
		rgbGen vertex
	}
}

broadside/cavemap
{
	nopicmip
	{
		map textures/broadside/cavemap.tga
		blendFunc GL_SRC_ALPHA GL_ONE_MINUS_SRC_ALPHA
		rgbGen vertex
	}
}

// daylight that falls through the hole in the roof
textures/broadside/c_ray
{
	surfaceparm nonsolid
	surfaceparm trans
	surfaceparm nomarks
	surfaceparm nolightmap
	cull none
	{
		clampmap textures/broadside/ray.tga
		blendFunc GL_ONE GL_ONE
		rgbGen wave sin .20 .035 0 .13
	}
}

// ------------------------------------------------------------ Wreckers' Shore (maps/lands/shore.py)

textures/broadside/s_rock
{
	qer_editorimage textures/broadside/s_rock.tga
	q3map_nonPlanar
	q3map_shadeAngle 50
	q3map_lightmapSampleSize 32
	{
		map $lightmap
		rgbGen identity
	}
	{
		map textures/broadside/s_rock.tga
		blendFunc GL_DST_COLOR GL_ZERO
		rgbGen identity
	}
	{
		map textures/broadside/shine.tga
		blendFunc GL_ONE GL_ONE
		tcGen environment
		rgbGen const ( .17 .20 .25 )
	}
}

textures/broadside/s_sand
{
	qer_editorimage textures/broadside/s_sand.tga
	q3map_nonPlanar
	q3map_shadeAngle 100
	q3map_lightmapSampleSize 32
	{
		map $lightmap
		rgbGen identity
	}
	{
		map textures/broadside/s_sand.tga
		blendFunc GL_DST_COLOR GL_ZERO
		rgbGen identity
	}
}

textures/broadside/s_wet
{
	qer_editorimage textures/broadside/s_sand.tga
	q3map_nonPlanar
	q3map_shadeAngle 100
	q3map_lightmapSampleSize 32
	{
		map $lightmap
		rgbGen identity
	}
	{
		map textures/broadside/s_sand.tga
		blendFunc GL_DST_COLOR GL_ZERO
		rgbGen identity
	}
	{
		map textures/broadside/shine.tga
		blendFunc GL_ONE GL_ONE
		tcGen environment
		rgbGen const ( .17 .20 .25 )
	}
}

textures/broadside/s_white
{
	qer_editorimage textures/broadside/s_white.tga
	q3map_nonPlanar
	q3map_shadeAngle 0
	q3map_lightmapSampleSize 16
	{
		map $lightmap
		rgbGen identity
	}
	{
		map textures/broadside/s_white.tga
		blendFunc GL_DST_COLOR GL_ZERO
		rgbGen identity
	}
}

textures/broadside/s_red
{
	qer_editorimage textures/broadside/s_red.tga
	q3map_nonPlanar
	q3map_shadeAngle 0
	q3map_lightmapSampleSize 16
	{
		map $lightmap
		rgbGen identity
	}
	{
		map textures/broadside/s_red.tga
		blendFunc GL_DST_COLOR GL_ZERO
		rgbGen identity
	}
}

textures/broadside/s_lamp
{
	qer_editorimage textures/broadside/i_flame1.tga
	surfaceparm nolightmap
	surfaceparm nomarks
	{
		map $whiteimage
		rgbGen const ( 1 .92 .66 )
	}
}

// over the shore where it's made: the evening sun doesn't get through, and nobody sees it
textures/broadside/stormshade
{
	qer_editorimage textures/broadside/puff.tga
	surfaceparm nolightmap
	surfaceparm nomarks
	surfaceparm nonsolid
	surfaceparm noimpact
	{
		map $whiteimage
		blendFunc GL_ZERO GL_ONE
	}
}

// the sky of the storm: around your head, it comes with the shore
broadside/stormdome
{
	cull none
	sort 5
	{
		map textures/broadside/stormcloud.tga
		blendFunc GL_SRC_ALPHA GL_ONE_MINUS_SRC_ALPHA
		rgbGen entity
		alphaGen entity
		tcMod scroll 0.011 0.004
	}
	{
		map textures/broadside/stormcloud.tga
		blendFunc GL_DST_COLOR GL_SRC_ALPHA
		rgbGen entity
		alphaGen const 0.5
		tcMod scale 0.5 0.5
		tcMod scroll -0.007 0.009
	}
}

broadside/stormfog
{
	cull none
	sort 6
	{
		clampmap textures/broadside/stormfog.tga
		blendFunc GL_SRC_ALPHA GL_ONE_MINUS_SRC_ALPHA
		rgbGen entity
		alphaGen entity
	}
}

broadside/rain
{
	cull none
	{
		map textures/broadside/rain.tga
		blendFunc GL_ONE GL_ONE
		rgbGen vertex
	}
}

broadside/beam_of_light
{
	cull none
	{
		clampmap textures/broadside/beamlight.tga
		blendFunc GL_ONE GL_ONE
		rgbGen vertex
	}
}

broadside/wave
{
	cull none
	{
		map textures/broadside/sea.tga
		blendFunc GL_SRC_ALPHA GL_ONE_MINUS_SRC_ALPHA
		rgbGen const ( .75 .85 .9 )
		alphaGen const 0.9
		tcMod scroll 0.05 0.7
	}
	{
		map textures/broadside/shine.tga
		blendFunc GL_ONE GL_ONE
		tcGen environment
		rgbGen const ( .25 .3 .36 )
	}
}

broadside/wavefoam
{
	cull none
	sort nearest
	{
		map textures/broadside/wavefoam.tga
		blendFunc GL_SRC_ALPHA GL_ONE_MINUS_SRC_ALPHA
		rgbGen const ( .86 .92 .97 )
		tcMod scroll 0.13 0
	}
}

broadside/shoremap
{
	nopicmip
	{
		map textures/broadside/shoremap.tga
		blendFunc GL_SRC_ALPHA GL_ONE_MINUS_SRC_ALPHA
		rgbGen vertex
	}
}

// ------------------------------------------------------------ The Hag's Mire

textures/broadside/m_mud
{
	qer_editorimage textures/broadside/m_mud.tga
	q3map_nonPlanar
	q3map_shadeAngle 100
	q3map_lightmapSampleSize 32
	{
		map $lightmap
		rgbGen identity
	}
	{
		map textures/broadside/m_mud.tga
		blendFunc GL_DST_COLOR GL_ZERO
		rgbGen identity
	}
	{
		map textures/broadside/shine.tga
		blendFunc GL_ONE GL_ONE
		tcGen environment
		rgbGen const ( .07 .10 .07 )
	}
}

textures/broadside/m_bark
{
	qer_editorimage textures/broadside/m_bark.tga
	q3map_nonPlanar
	q3map_shadeAngle 70
	q3map_lightmapSampleSize 32
	{
		map $lightmap
		rgbGen identity
	}
	{
		map textures/broadside/m_bark.tga
		blendFunc GL_DST_COLOR GL_ZERO
		rgbGen identity
	}
}

textures/broadside/m_stone
{
	qer_editorimage textures/broadside/m_stone.tga
	q3map_nonPlanar
	q3map_shadeAngle 20
	q3map_lightmapSampleSize 16
	{
		map $lightmap
		rgbGen identity
	}
	{
		map textures/broadside/m_stone.tga
		blendFunc GL_DST_COLOR GL_ZERO
		rgbGen identity
	}
}

textures/broadside/m_thatch
{
	qer_editorimage textures/broadside/m_thatch.tga
	q3map_nonPlanar
	q3map_shadeAngle 60
	q3map_lightmapSampleSize 16
	{
		map $lightmap
		rgbGen identity
	}
	{
		map textures/broadside/m_thatch.tga
		blendFunc GL_DST_COLOR GL_ZERO
		rgbGen identity
	}
}

textures/broadside/m_swamp
{
	qer_editorimage textures/broadside/m_swamp.tga
	surfaceparm nolightmap
	surfaceparm nonsolid
	surfaceparm nomarks
	surfaceparm noimpact
	surfaceparm trans
	cull none
	sort 7
	{
		map textures/broadside/m_swamp.tga
		blendFunc GL_SRC_ALPHA GL_ONE_MINUS_SRC_ALPHA
		rgbGen const ( .62 .74 .55 )
		tcMod turb 0 .03 0 .07
		tcMod scale .7 .7
	}
	{
		map textures/broadside/m_brew.tga
		blendFunc GL_ONE GL_ONE
		rgbGen wave sin .07 .03 0 .11
		tcMod scroll .009 .006
		tcMod scale .35 .35
	}
}

textures/broadside/m_moss
{
	qer_editorimage textures/broadside/m_moss.tga
	surfaceparm nolightmap
	surfaceparm pointlight
	surfaceparm nonsolid
	surfaceparm nomarks
	surfaceparm noimpact
	surfaceparm trans
	cull none
	deformVertexes move 2 1 0 sin 0 1 0 .13
	{
		clampmap textures/broadside/m_moss.tga
		alphaFunc GE128
		depthWrite
		rgbGen exactVertex
	}
}

broadside/map_pumpkin
{
	q3map_nolightmap
	surfaceparm pointlight
	{
		map textures/broadside/pumpkin.tga
		rgbGen exactVertex
	}
	{
		map textures/broadside/pumpkin.tga
		blendFunc GL_ONE GL_ONE
		rgbGen wave noise .30 .10 0 5
	}
}

broadside/brew
{
	{
		map textures/broadside/m_brew.tga
		rgbGen identity
		tcMod turb 0 .08 0 .3
		tcMod scroll .05 .03
	}
}

broadside/moon
{
	cull none
	sort 5
	{
		clampmap textures/broadside/m_moon.tga
		blendFunc GL_ONE GL_ONE
		rgbGen vertex
	}
}

broadside/pumpkin
{
	cull none
	{
		map textures/broadside/pumpkin.tga
		rgbGen lightingDiffuse
	}
}

broadside/feathers
{
	cull none
	{
		map textures/broadside/feathers.tga
		rgbGen lightingDiffuse
	}
}

broadside/scales
{
	cull none
	{
		map textures/broadside/scales.tga
		rgbGen lightingDiffuse
	}
}

broadside/burlap
{
	cull none
	{
		map textures/broadside/burlap.tga
		rgbGen lightingDiffuse
	}
}

broadside/rotten
{
	cull none
	{
		map textures/broadside/rotten.tga
		rgbGen lightingDiffuse
	}
}

// the doll: sacking in the colour of whoever it is
broadside/dollcloth
{
	cull none
	{
		map textures/broadside/burlap.tga
		rgbGen lightingDiffuse
	}
	{
		map textures/broadside/burlap.tga
		blendFunc GL_DST_COLOR GL_SRC_COLOR
		rgbGen entity
	}
}

broadside/redthread
{
	{
		map $whiteimage
		rgbGen const ( .72 .03 .04 )
	}
	{
		map $whiteimage
		blendFunc GL_DST_COLOR GL_SRC_COLOR
		rgbGen lightingDiffuse
	}
}

broadside/thread
{
	cull none
	{
		map $whiteimage
		blendFunc GL_SRC_ALPHA GL_ONE_MINUS_SRC_ALPHA
		rgbGen vertex
		alphaGen vertex
	}
}

broadside/glass
{
	cull none
	{
		map textures/broadside/glass.tga
		tcGen environment
		rgbGen identity
	}
	{
		map textures/broadside/glass.tga
		blendFunc GL_ONE GL_ONE
		tcMod scroll .06 .02
		rgbGen const ( .22 .26 .3 )
	}
}

// over the copies that come out of the mirror
broadside/mirrorskin
{
	{
		map textures/broadside/glass.tga
		blendFunc GL_ONE GL_ONE
		tcGen environment
		rgbGen entity
	}
}

broadside/miremap
{
	nopicmip
	{
		map textures/broadside/miremap.tga
		blendFunc GL_SRC_ALPHA GL_ONE_MINUS_SRC_ALPHA
		rgbGen vertex
	}
}
