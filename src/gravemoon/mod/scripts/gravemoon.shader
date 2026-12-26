// Grave Moon. The pictures are made by src/gravemoon/tools/make_assets.py

textures/gravemoon/sky
{
	qer_editorimage env/gravemoon_ft.jpg
	surfaceparm noimpact
	surfaceparm nolightmap
	surfaceparm sky
	q3map_lightRGB .55 .75 .62
	q3map_skyLight 190 3
	q3map_sun .8 .95 .8 170 246 34
	skyparms env/gravemoon - -
}

textures/gravemoon/candle
{
	qer_editorimage textures/gravemoon/candle.tga
	q3map_lightRGB .4 1 .3
	q3map_surfacelight 1500
	surfaceparm nomarks
	surfaceparm nolightmap
	{
		map textures/gravemoon/candle.tga
	}
}

// Mould on the dead
gravemoon/rot
{
	{
		map textures/gravemoon/rot.tga
		blendFunc GL_SRC_ALPHA GL_ONE_MINUS_SRC_ALPHA
		rgbGen lightingDiffuse
		tcMod scale 2 2
	}
}

// Skeletons glow a little
gravemoon/soul
{
	{
		map textures/gravemoon/soul.tga
		blendFunc GL_ONE GL_ONE
		tcMod scroll .05 .2
	}
}

gravemoon/eye
{
	cull none
	{
		map textures/gravemoon/eye.tga
		blendFunc GL_ONE GL_ONE
		rgbGen vertex
	}
}

gravemoon/dust
{
	cull none
	{
		map textures/gravemoon/dust.tga
		blendFunc GL_SRC_ALPHA GL_ONE_MINUS_SRC_ALPHA
		rgbGen vertex
		alphaGen vertex
	}
}

// You can't leave over the walls, but shots can
textures/gravemoon/clip
{
	surfaceparm nodraw
	surfaceparm nolightmap
	surfaceparm nonsolid
	surfaceparm trans
	surfaceparm nomarks
	surfaceparm noimpact
	surfaceparm playerclip
}

// ------ The guns: Bone Staff, Toad Hex, Fly Jar

gravemoon/bone
{
	{
		map textures/gravemoon/bone.tga
		rgbGen lightingDiffuse
	}
}

gravemoon/wood
{
	{
		map textures/gravemoon/wood.tga
		rgbGen lightingDiffuse
	}
}

gravemoon/iron
{
	{
		map textures/gravemoon/iron.tga
		rgbGen lightingDiffuse
	}
	{
		map textures/gravemoon/shine.tga
		blendFunc GL_ONE GL_ONE
		tcGen environment
		rgbGen const ( .6 .6 .6 )
	}
}

gravemoon/toad
{
	{
		map textures/gravemoon/toad.tga
		rgbGen lightingDiffuse
	}
	{
		map textures/gravemoon/shine.tga
		blendFunc GL_ONE GL_ONE
		tcGen environment
		rgbGen const ( .35 .45 .25 )
	}
}

gravemoon/glow
{
	{
		map textures/gravemoon/candle.tga
		rgbGen const ( .35 1 .25 )
	}
	{
		map textures/gravemoon/eye.tga
		blendFunc GL_ONE GL_ONE
		tcGen environment
		rgbGen const ( .35 1 .25 )
	}
}

gravemoon/goo
{
	{
		map textures/gravemoon/candle.tga
		rgbGen const ( .45 1 .20 )
	}
	{
		map textures/gravemoon/eye.tga
		blendFunc GL_ONE GL_ONE
		tcGen environment
		rgbGen const ( .45 1 .20 )
	}
}

gravemoon/toadEye
{
	{
		map textures/gravemoon/candle.tga
		rgbGen const ( 1 .75 .10 )
	}
	{
		map textures/gravemoon/eye.tga
		blendFunc GL_ONE GL_ONE
		tcGen environment
		rgbGen const ( 1 .75 .10 )
	}
}

gravemoon/black
{
	{
		map $whiteimage
		rgbGen const ( 0 0 0 )
	}
}

gravemoon/fliesIn
{
	{
		map $whiteimage
		rgbGen const ( .03 .04 .02 )
	}
}

gravemoon/glass
{
	cull none
	{
		map textures/gravemoon/shine.tga
		blendFunc GL_ONE GL_ONE
		tcGen environment
	}
	{
		map $whiteimage
		blendFunc GL_ONE GL_ONE
		rgbGen const ( .05 .10 .05 )
	}
}

gravemoon/ammo_staff
{
	{
		map textures/gravemoon/bone.tga
		rgbGen lightingDiffuse
	}
}

gravemoon/ammo_toad
{
	{
		map textures/gravemoon/toad.tga
		rgbGen lightingDiffuse
	}
	{
		map textures/gravemoon/shine.tga
		blendFunc GL_ONE GL_ONE
		tcGen environment
		rgbGen const ( .45 .6 .3 )
	}
}

gravemoon/ammo_flies
{
	{
		map textures/gravemoon/rot.tga
		rgbGen lightingDiffuse
	}
}

gravemoon/fly
{
	cull none
	{
		map textures/gravemoon/fly.tga
		blendFunc GL_SRC_ALPHA GL_ONE_MINUS_SRC_ALPHA
	}
}

// A dead one that somebody has raised
gravemoon/servant
{
	{
		map textures/gravemoon/soul.tga
		blendFunc GL_ONE GL_ONE
		rgbGen const ( 1 .2 1 )
		tcMod scroll .1 .5
	}
	{
		map textures/gravemoon/shine.tga
		blendFunc GL_ONE GL_ONE
		tcGen environment
		rgbGen const ( .55 .10 .75 )
	}
}

icons/iconw_bonestaff
{
	nopicmip
	{
		clampmap icons/iconw_bonestaff.tga
		blendFunc GL_SRC_ALPHA GL_ONE_MINUS_SRC_ALPHA
		rgbGen identityLighting
		alphaGen vertex
	}
}

icons/iconw_toadhex
{
	nopicmip
	{
		clampmap icons/iconw_toadhex.tga
		blendFunc GL_SRC_ALPHA GL_ONE_MINUS_SRC_ALPHA
		rgbGen identityLighting
		alphaGen vertex
	}
}

icons/iconw_flyjar
{
	nopicmip
	{
		clampmap icons/iconw_flyjar.tga
		blendFunc GL_SRC_ALPHA GL_ONE_MINUS_SRC_ALPHA
		rgbGen identityLighting
		alphaGen vertex
	}
}

icons/iconw_strangleroot
{
	nopicmip
	{
		clampmap icons/iconw_strangleroot.tga
		blendFunc GL_SRC_ALPHA GL_ONE_MINUS_SRC_ALPHA
		rgbGen identityLighting
		alphaGen vertex
	}
}

gravemoon/bark
{
	{
		map textures/gravemoon/bark.tga
		rgbGen lightingDiffuse
	}
}

gravemoon/ember
{
	{
		map textures/gravemoon/rot.tga
		rgbGen const ( 1 .45 .2 )
	}
	{
		map textures/gravemoon/eye.tga
		blendFunc GL_ONE GL_ONE
		tcGen environment
		rgbGen wave sin .8 .2 0 1
	}
	{
		map $whiteimage
		blendFunc GL_ONE GL_ONE
		rgbGen const ( .55 .16 .03 )
	}
}

// ------ The swamp (textures/gravemoon/mud and bark have no shader)
textures/gravemoon/swamp
{
	qer_editorimage textures/gravemoon/swamp.tga
	surfaceparm water
	surfaceparm trans
	surfaceparm nonsolid
	surfaceparm nomarks
	surfaceparm nolightmap
	q3map_globaltexture
	tessSize 128
	cull none
	deformVertexes wave 160 sin 0 1.5 0 .25
	{
		map textures/gravemoon/swamp.tga
		blendFunc GL_SRC_ALPHA GL_ONE_MINUS_SRC_ALPHA
		rgbGen identityLighting
		tcMod scale .5 .5
		tcMod turb 0 .03 0 .08
		tcMod scroll .008 .004
	}
}

// low mist over the water
textures/gravemoon/mist
{
	qer_editorimage textures/gravemoon/dust.tga
	surfaceparm fog
	surfaceparm trans
	surfaceparm nonsolid
	surfaceparm nolightmap
	fogparms ( .10 .17 .09 ) 260
}

textures/gravemoon/shroom
{
	qer_editorimage textures/gravemoon/shroom.tga
	q3map_lightimage textures/gravemoon/shroomglow.tga
	q3map_surfacelight 900
	{
		map $lightmap
		rgbGen identity
	}
	{
		map textures/gravemoon/shroom.tga
		blendFunc GL_DST_COLOR GL_ZERO
		rgbGen identity
	}
	{
		map textures/gravemoon/shroomglow.tga
		blendFunc GL_ONE GL_ONE
		rgbGen wave sin .75 .25 0 .5
	}
}
