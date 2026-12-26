// Slag Works. The pictures are made by src/slagworks/tools/make_assets.py

// Conveyor belts. How fast the picture moves = speed / 128 (see src/slagworks/maps/slag_works.py)
textures/slagworks/belt_east
{
	qer_editorimage textures/slagworks/belt.tga
	surfaceparm nomarks
	{
		map $lightmap
		rgbGen identity
	}
	{
		map textures/slagworks/belt.tga
		blendFunc GL_DST_COLOR GL_ZERO
		tcMod scroll -1.5625 0
		rgbGen identity
	}
}

textures/slagworks/belt_west
{
	qer_editorimage textures/slagworks/belt.tga
	surfaceparm nomarks
	{
		map $lightmap
		rgbGen identity
	}
	{
		map textures/slagworks/belt.tga
		blendFunc GL_DST_COLOR GL_ZERO
		tcMod scale -1 1
		tcMod scroll -1.5625 0
		rgbGen identity
	}
}

textures/slagworks/hazard
{
	qer_editorimage textures/slagworks/hazard.tga
	{
		map $lightmap
		rgbGen identity
	}
	{
		map textures/slagworks/hazard.tga
		blendFunc GL_DST_COLOR GL_ZERO
		rgbGen identity
	}
}

// Solid: the inside of a furnace
textures/slagworks/glow
{
	qer_editorimage textures/slagworks/molten.tga
	q3map_lightimage textures/slagworks/molten.tga
	q3map_surfacelight 2500
	surfaceparm nolightmap
	surfaceparm nomarks
	{
		map textures/slagworks/molten.tga
		tcMod turb 0 .08 0 .12
		tcMod scroll .01 .02
	}
	{
		map textures/slagworks/molten.tga
		blendFunc GL_ONE GL_ONE
		tcMod scale .7 .7
		tcMod scroll -.02 .01
		rgbGen wave sin .3 .15 0 .4
	}
}

// Not solid: what you swim in, for as long as you last
textures/slagworks/molten
{
	qer_editorimage textures/slagworks/molten.tga
	q3map_lightimage textures/slagworks/molten.tga
	q3map_globaltexture
	q3map_surfacelight 1300
	surfaceparm trans
	surfaceparm noimpact
	surfaceparm lava
	surfaceparm nolightmap
	cull disable
	tesssize 128
	deformVertexes wave 100 sin 2 2 .1 0.12
	{
		map textures/slagworks/molten.tga
		tcMod scale .5 .5
		tcMod turb 0 .15 0 .07
	}
	{
		map textures/slagworks/molten.tga
		blendFunc GL_ONE GL_ONE
		tcMod scale .35 .35
		tcMod scroll .02 .013
		rgbGen wave sin .25 .1 0 .3
	}
}

// It comes down out of a ladle (drawn by CG_Pour)
slagworks/stream
{
	nopicmip
	cull disable
	{
		map textures/slagworks/pour.tga
		tcMod scroll 0 -4
		rgbGen identity
	}
	{
		map textures/slagworks/pour.tga
		blendFunc GL_ONE GL_ONE
		tcMod scale 2 .7
		tcMod scroll .1 -5
		rgbGen wave sin .35 .1 0 2
	}
}

// ---- The guns (code: cgame/cg_slagguns.c) ----

// A blob of molten metal, a flame, a drop
slagworks/glob
{
	nopicmip
	cull disable
	{
		map textures/slagworks/glob.tga
		blendFunc GL_SRC_ALPHA GL_ONE
		rgbGen entity
		alphaGen entity
	}
}

// Lies on the floor. First a dark crust...
slagworks/crust
{
	nopicmip
	cull disable
	polygonOffset
	sort decal
	{
		clampmap textures/slagworks/crust.tga
		blendFunc GL_SRC_ALPHA GL_ONE_MINUS_SRC_ALPHA
		rgbGen vertex
		alphaGen vertex
	}
}

// ...and on it, as long as it's hot
slagworks/puddle
{
	nopicmip
	cull disable
	polygonOffset
	sort 5
	{
		clampmap textures/slagworks/puddle.tga
		blendFunc GL_ONE GL_ONE
		rgbGen vertex
	}
}

// Drawn over Quake 3's guns
slagworks/hotGun
{
	{
		map textures/slagworks/molten.tga
		blendFunc GL_ONE GL_ONE
		tcGen environment
		tcMod scroll .07 .11
		rgbGen wave sin .2 .08 0 .8
	}
}

slagworks/magnetGun
{
	{
		map textures/slagworks/arc.tga
		blendFunc GL_ONE GL_ONE
		tcGen environment
		tcMod scroll .6 .23
		rgbGen wave sin .25 .1 0 1.5
	}
}

slagworks/magnetBeam
{
	nopicmip
	cull disable
	{
		map textures/slagworks/arc.tga
		blendFunc GL_ONE GL_ONE
		tcMod scroll -3.1 0
		rgbGen const ( 0.3 0.3 0.3 )
	}
	{
		map textures/slagworks/arc.tga
		blendFunc GL_ONE GL_ONE
		tcMod scale 1.7 1
		tcMod scroll -4.7 0
		rgbGen wave sin .15 .1 0 9
	}
}

slagworks/magnetGlow
{
	nopicmip
	cull disable
	{
		clampmap textures/slagworks/magnetglow.tga
		blendFunc GL_SRC_ALPHA GL_ONE
		rgbGen entity
		alphaGen entity
	}
}

// The ammo
slagworks/can
{
	cull disable
	{
		map textures/slagworks/hazard.tga
		rgbGen lightingDiffuse
	}
}

slagworks/canHot
{
	{
		map textures/slagworks/molten.tga
		tcMod scroll .05 .1
	}
}

slagworks/cell
{
	{
		map textures/slagworks/steel.tga
		rgbGen lightingDiffuse
	}
}

slagworks/cellHot
{
	{
		map textures/slagworks/arc.tga
		tcMod scroll 1.3 0
	}
	{
		map textures/slagworks/arc.tga
		blendFunc GL_ONE GL_ONE
		tcMod scale 1 -1
		tcMod scroll -.9 0
	}
}

// Somebody the metal got: black skin, and it glows through. (rgbGen entity = how hot)
slagworks/body
{
	{
		map textures/slagworks/crust2.tga
		rgbGen lightingDiffuse
	}
	{
		map textures/slagworks/molten.tga
		blendFunc GL_ONE GL_ONE
		tcMod scale 1.5 1.5
		tcMod scroll .02 .05
		rgbGen entity
	}
}
