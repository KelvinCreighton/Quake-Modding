// Shaders (materials) used by the minimods code.
// Only textures that ship with Quake 3 are used, so nothing extra is needed.

// MIRV launcher: orange shimmer on the gun, the pickup and the rocket
minimods/mirvGlow
{
	deformVertexes wave 100 sin 0.5 0 0 0
	{
		map textures/effects/envmapyel.tga
		blendfunc GL_ONE GL_ONE
		rgbGen const ( 1.0 0.45 0.1 )
		tcGen environment
		tcMod rotate 30
		tcMod scroll 1 .1
	}
}

// Pink "no fall damage" surface for map landing pads (mm_end4)
textures/minimods/nofalldamage
{
	qer_editorimage textures/minimods/nofalldamage.tga
	surfaceparm nodamage
	q3map_surfacelight 60
	q3map_lightimage textures/minimods/nofalldamage.tga
	{
		map textures/minimods/nofalldamage.tga
		rgbGen identity
	}
	{
		map $lightmap
		rgbGen identity
		blendfunc gl_dst_color gl_zero
	}
	{
		map textures/minimods/nofalldamage.tga
		blendfunc gl_one gl_one
		rgbGen wave sin 0.25 0.15 0 0.5
	}
}

// Freeze gun: icy blue shell on frozen players, the gun and its pickup
minimods/ice
{
	{
		map textures/effects/envmapblue.tga
		blendfunc GL_ONE GL_ONE
		rgbGen const ( 0.6 0.9 1.0 )
		tcGen environment
		tcMod scroll 0.05 0.02
	}
}

// Smoke launcher: one puff of its clouds (color and fading come from cg_smoke.c)
minimods/smoke
{
	cull none
	{
		map gfx/misc/smokepuff3.tga
		blendFunc GL_SRC_ALPHA GL_ONE_MINUS_SRC_ALPHA
		rgbGen vertex
		alphaGen vertex
	}
}

// Smoke launcher: Quake 3's fog clouds drifting over the gun and its pickup
minimods/smokeGun
{
	{
		map textures/liquids/kc_fogcloud3.tga
		blendfunc GL_ONE GL_ONE
		rgbGen const ( 0.15 0.15 0.15 )
		tcGen environment
		tcMod scroll 0.1 0.05
	}
}

// Gore (cg_gore.c): stains on surfaces
minimods/bloodDecal
{
	nopicmip
	cull none
	polygonOffset
	{
		clampmap gfx/damage/blood_stain.tga
		blendFunc GL_SRC_ALPHA GL_ONE_MINUS_SRC_ALPHA
		rgbGen vertex
		alphaGen vertex
	}
}

// Gore: drops in the air
minimods/bloodDrop
{
	cull none
	{
		map $whiteimage
		blendFunc GL_SRC_ALPHA GL_ONE_MINUS_SRC_ALPHA
		rgbGen vertex
		alphaGen vertex
	}
}

// Gore: blood running down walls
minimods/bloodDrip
{
	cull none
	polygonOffset
	{
		map $whiteimage
		blendFunc GL_SRC_ALPHA GL_ONE_MINUS_SRC_ALPHA
		rgbGen vertex
		alphaGen vertex
	}
}

// Gore: blood on the screen
minimods/bloodScreen
{
	nopicmip
	{
		clampmap gfx/damage/blood_stain.tga
		blendFunc GL_SRC_ALPHA GL_ONE_MINUS_SRC_ALPHA
		rgbGen vertex
		alphaGen vertex
	}
}

// Gore: burnt black, with a little glow left in the cracks
minimods/charred
{
	{
		map models/gibs/gibs.jpg
		rgbGen const ( 0.09 0.08 0.08 )
	}
	{
		map textures/liquids/kc_fogcloud3.tga
		blendfunc GL_DST_COLOR GL_ONE
		rgbGen wave sin 0.35 0.25 0 0.7
		tcMod scale 2 2
	}
}

// Gore models (src/tools/make_gore_models.py)
minimods/bone
{
	{
		map models/gore/bone.tga
		rgbGen lightingDiffuse
	}
}

// wet: with a reflection
minimods/flesh
{
	{
		map models/gore/flesh.tga
		rgbGen lightingDiffuse
	}
	{
		map textures/effects/tinfx.jpg
		blendfunc GL_ONE GL_ONE
		rgbGen const ( 0.22 0.16 0.16 )
		tcGen environment
	}
}

minimods/eye
{
	nopicmip
	{
		map models/gore/eye.tga
		rgbGen lightingDiffuse
	}
	{
		map textures/effects/tinfx.jpg
		blendfunc GL_ONE GL_ONE
		rgbGen const ( 0.25 0.25 0.25 )
		tcGen environment
	}
}

minimods/gut
{
	cull none
	{
		map models/gore/gut.tga
		blendFunc GL_SRC_ALPHA GL_ONE_MINUS_SRC_ALPHA
		rgbGen vertex
		alphaGen vertex
	}
}

minimods/iceChunk
{
	{
		map textures/effects/envmapblue.jpg
		rgbGen const ( 0.75 0.9 1.0 )
		tcGen environment
	}
	{
		map $whiteimage
		blendfunc GL_ONE GL_ONE
		rgbGen const ( 0.10 0.20 0.26 )
	}
}

// what the lightning gun leaves
minimods/burntBone
{
	{
		map models/gore/bone.tga
		rgbGen const ( 0.21 0.18 0.16 )
	}
	{
		map textures/liquids/kc_fogcloud3.tga
		blendfunc GL_DST_COLOR GL_ONE
		rgbGen wave sin 0.35 0.25 0 0.7
		tcMod scale 2 2
	}
}

// and how it shows them while it's killing somebody
minimods/xray
{
	{
		map $whiteimage
		rgbGen const ( 0.55 0.85 1.0 )
	}
	{
		map textures/effects/envmapblue.jpg
		blendfunc GL_ONE GL_ONE
		tcGen environment
	}
}

// Freeze gun: ice on the map (cg_ice.c, src/tools/make_ice.py)
minimods/icePatch
{
	cull none
	polygonOffset
	{
		clampmap gfx/minimods/ice_patch.tga
		blendFunc GL_SRC_ALPHA GL_ONE_MINUS_SRC_ALPHA
		rgbGen vertex
		alphaGen vertex
	}
}

minimods/iceCrystal
{
	cull none
	sort 10
	{
		map $whiteimage
		blendFunc GL_SRC_ALPHA GL_ONE_MINUS_SRC_ALPHA
		rgbGen vertex
		alphaGen vertex
		depthWrite
	}
}

// Freeze gun: ice on your screen while you're frozen (src/tools/make_frost.py)
minimods/frost
{
	nopicmip
	{
		clampmap gfx/minimods/frost.tga
		blendFunc GL_SRC_ALPHA GL_ONE_MINUS_SRC_ALPHA
		rgbGen vertex
		alphaGen vertex
	}
}

// Swap gun: players seen through walls while you hold it
minimods/swapSight
{
	{
		map $whiteimage
		blendfunc GL_ONE GL_ONE
		rgbGen const ( 0.30 0.08 0.42 )
	}
	{
		map textures/effects/envmappurp.jpg
		blendfunc GL_ONE GL_ONE
		tcGen environment
		tcMod scroll 0.1 0.2
	}
}

// Swap gun: its thick beam (CG_AddSwapBeams)
minimods/swapBeam
{
	cull none
	{
		map gfx/misc/railcorethin_mono.tga
		blendfunc GL_ONE GL_ONE
		rgbGen vertex
		tcMod scroll -1 0
	}
}

// Swing grapple: rope and web (CG_WebStrand)
minimods/web
{
	cull none
	{
		map $whiteimage
		rgbGen vertex
	}
}

// Steep roof you always slide off (mm_t6copy's tunnels; see PM_GroundTrace)
textures/minimods/slideroof
{
	qer_editorimage textures/base_trim/dirty_pewter.jpg
	surfaceparm slick
	surfaceparm metalsteps
	{
		map $lightmap
		rgbGen identity
	}
	{
		map textures/base_trim/dirty_pewter.jpg
		blendFunc GL_DST_COLOR GL_ZERO
		rgbGen identity
	}
}

// Gore of those who don't bleed red (goreSpecies in cg_gore.c): white pictures,
// coloured by the vertices
minimods/stain
{
	nopicmip
	cull none
	polygonOffset
	{
		clampmap models/gore/stain.tga
		blendFunc GL_SRC_ALPHA GL_ONE_MINUS_SRC_ALPHA
		rgbGen vertex
		alphaGen vertex
	}
}

minimods/stainScreen
{
	nopicmip
	{
		clampmap models/gore/stain.tga
		blendFunc GL_SRC_ALPHA GL_ONE_MINUS_SRC_ALPHA
		rgbGen vertex
		alphaGen vertex
	}
}

minimods/gutGrey
{
	cull none
	{
		map models/gore/gutgrey.tga
		blendFunc GL_SRC_ALPHA GL_ONE_MINUS_SRC_ALPHA
		rgbGen vertex
		alphaGen vertex
	}
}

minimods/goreMetal
{
	{
		map models/gore/metal.tga
		rgbGen lightingDiffuse
	}
	{
		map textures/effects/tinfx.jpg
		blendfunc GL_ONE GL_ONE
		rgbGen const ( 0.3 0.3 0.33 )
		tcGen environment
	}
}

minimods/meatGreen
{
	{
		map models/gore/meat.tga
		rgbGen lightingDiffuse
	}
	{
		map $whiteimage
		blendfunc GL_DST_COLOR GL_ZERO
		rgbGen const ( 0.42 0.85 0.18 )
	}
	{
		map textures/effects/tinfx.jpg
		blendfunc GL_ONE GL_ONE
		rgbGen const ( 0.12 0.2 0.08 )
		tcGen environment
	}
}

minimods/meatAmber
{
	{
		map models/gore/meat.tga
		rgbGen lightingDiffuse
	}
	{
		map $whiteimage
		blendfunc GL_DST_COLOR GL_ZERO
		rgbGen const ( 1.0 0.62 0.12 )
	}
	{
		map textures/effects/tinfx.jpg
		blendfunc GL_ONE GL_ONE
		rgbGen const ( 0.22 0.16 0.06 )
		tcGen environment
	}
}

minimods/meatTar
{
	{
		map models/gore/meat.tga
		rgbGen lightingDiffuse
	}
	{
		map $whiteimage
		blendfunc GL_DST_COLOR GL_ZERO
		rgbGen const ( 0.32 0.16 0.2 )
	}
	{
		map textures/effects/tinfx.jpg
		blendfunc GL_ONE GL_ONE
		rgbGen const ( 0.2 0.14 0.16 )
		tcGen environment
	}
}

minimods/meatOld
{
	{
		map models/gore/meat.tga
		rgbGen lightingDiffuse
	}
	{
		map $whiteimage
		blendfunc GL_DST_COLOR GL_ZERO
		rgbGen const ( 0.5 0.24 0.17 )
	}
}

minimods/boneGreen
{
	{
		map models/gore/bone.tga
		rgbGen lightingDiffuse
	}
	{
		map $whiteimage
		blendfunc GL_DST_COLOR GL_ZERO
		rgbGen const ( 0.7 0.95 0.6 )
	}
}

minimods/boneAmber
{
	{
		map models/gore/bone.tga
		rgbGen lightingDiffuse
	}
	{
		map $whiteimage
		blendfunc GL_DST_COLOR GL_ZERO
		rgbGen const ( 0.95 0.72 0.42 )
	}
}

minimods/boneTar
{
	{
		map models/gore/bone.tga
		rgbGen lightingDiffuse
	}
	{
		map $whiteimage
		blendfunc GL_DST_COLOR GL_ZERO
		rgbGen const ( 0.4 0.34 0.34 )
	}
}

minimods/boneOld
{
	{
		map models/gore/bone.tga
		rgbGen lightingDiffuse
	}
	{
		map $whiteimage
		blendfunc GL_DST_COLOR GL_ZERO
		rgbGen const ( 0.72 0.62 0.45 )
	}
}

// Mechanical spider (src/tools/make_spider.py)
minimods/spiderMetal
{
	{
		map models/gore/metal.tga
		rgbGen lightingDiffuse
	}
	{
		map textures/effects/tinfx.jpg
		blendfunc GL_ONE GL_ONE
		rgbGen const ( 0.28 0.26 0.26 )
		tcGen environment
	}
}

minimods/spiderEye
{
	{
		map $whiteimage
		rgbGen const ( 1.0 0.12 0.02 )
	}
}

minimods/spiderLamp
{
	{
		map $whiteimage
		rgbGen wave square 0.6 0.4 0 5
	}
	{
		map $whiteimage
		blendfunc GL_DST_COLOR GL_ZERO
		rgbGen const ( 1.0 0.1 0.05 )
	}
}
