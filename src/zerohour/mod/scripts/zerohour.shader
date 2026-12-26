// Zero Hour. The pictures are made by src/zerohour/tools/make_assets.py

// The city at night, in the rain
textures/zerohour/sky
{
	qer_editorimage env/zerohour_ft.jpg
	surfaceparm noimpact
	surfaceparm nolightmap
	surfaceparm sky
	q3map_lightRGB .55 .42 .9
	q3map_skyLight 90 3
	skyparms env/zerohour - -
}

// Dark plates, with a panel of circuits that glows
textures/zerohour/wall
{
	qer_editorimage textures/zerohour/wall.tga
	{
		map $lightmap
		rgbGen identity
	}
	{
		map textures/zerohour/wall.tga
		blendFunc GL_DST_COLOR GL_ZERO
		rgbGen identity
	}
	{
		map textures/zerohour/wall_glow.tga
		blendFunc GL_ONE GL_ONE
		rgbGen wave sin .6 .2 0 .2
	}
}

textures/zerohour/neon_cyan
{
	qer_editorimage textures/zerohour/neon_cyan.tga
	q3map_lightRGB .1 .85 1
	q3map_surfacelight 900
	surfaceparm nomarks
	surfaceparm nolightmap
	{
		map textures/zerohour/neon_cyan.tga
	}
}

textures/zerohour/neon_pink
{
	qer_editorimage textures/zerohour/neon_pink.tga
	q3map_lightRGB 1 .1 .6
	q3map_surfacelight 900
	surfaceparm nomarks
	surfaceparm nolightmap
	{
		map textures/zerohour/neon_pink.tga
	}
}

textures/zerohour/neon_amber
{
	qer_editorimage textures/zerohour/neon_amber.tga
	q3map_lightRGB 1 .55 .12
	q3map_surfacelight 900
	surfaceparm nomarks
	surfaceparm nolightmap
	{
		map textures/zerohour/neon_amber.tga
	}
}

// The same on things that move: they don't light the map
textures/zerohour/mneon_cyan
{
	qer_editorimage textures/zerohour/neon_cyan.tga
	surfaceparm nomarks
	surfaceparm nolightmap
	{
		map textures/zerohour/neon_cyan.tga
	}
}

textures/zerohour/mneon_pink
{
	qer_editorimage textures/zerohour/neon_pink.tga
	surfaceparm nomarks
	surfaceparm nolightmap
	{
		map textures/zerohour/neon_pink.tga
	}
}

textures/zerohour/mneon_amber
{
	qer_editorimage textures/zerohour/neon_amber.tga
	surfaceparm nomarks
	surfaceparm nolightmap
	{
		map textures/zerohour/neon_amber.tga
	}
}

// The mainspring
textures/zerohour/spring
{
	qer_editorimage textures/zerohour/spring.tga
	q3map_lightRGB 1 .6 .15
	q3map_surfacelight 500
	surfaceparm nomarks
	surfaceparm nolightmap
	{
		map textures/zerohour/spring.tga
		rgbGen wave sin .85 .15 0 .5
	}
}

// The clock face. You see the city through it
textures/zerohour/dial
{
	qer_editorimage textures/zerohour/dial.tga
	surfaceparm trans
	surfaceparm nomarks
	surfaceparm nolightmap
	q3map_lightRGB .1 .8 1
	q3map_surfacelight 180
	cull disable
	{
		map textures/zerohour/dial.tga
		blendFunc GL_ONE GL_ONE
		rgbGen wave sin .9 .1 0 .3
	}
}

// An axle: its colour comes from the game (CG_AxleColour), blue = runs, red = broken
textures/zerohour/axle
{
	qer_editorimage textures/zerohour/axle.tga
	surfaceparm nomarks
	surfaceparm nolightmap
	{
		map textures/zerohour/axle.tga
		tcMod scroll 0 .35
		rgbGen entity
	}
	{
		map textures/zerohour/circuit_glow.tga
		blendFunc GL_ONE GL_ONE
		tcMod scroll .1 -.5
		rgbGen entity
	}
}

// A neon ring in the void: you fall in, it throws you back
textures/zerohour/ringfield
{
	qer_editorimage textures/zerohour/bubble.tga
	surfaceparm trans
	surfaceparm nonsolid
	surfaceparm nomarks
	surfaceparm nolightmap
	cull disable
	{
		map textures/zerohour/bubble.tga
		blendFunc GL_ONE GL_ONE
		tcMod scroll .2 .3
		rgbGen wave sin .7 .3 0 .8
	}
}

textures/zerohour/jump
{
	qer_editorimage textures/zerohour/glow.tga
	surfaceparm nomarks
	surfaceparm nodamage
	{
		map $lightmap
		rgbGen identity
	}
	{
		map textures/zerohour/steel.tga
		blendFunc GL_DST_COLOR GL_ZERO
		rgbGen identity
	}
	{
		clampmap textures/zerohour/ring.tga
		blendFunc GL_ONE GL_ONE
		tcMod stretch sawtooth 1.3 -1 0 1.2
		rgbGen wave sawtooth 0 1 0 1.2
	}
	{
		clampmap textures/zerohour/ring.tga
		blendFunc GL_ONE GL_ONE
		rgbGen identity
	}
}

// ---- cgame/cg_clock.c ----

zerohour/holo
{
	nopicmip
	cull disable
	deformVertexes wave 40 sin 0 1.2 0 9
	{
		map textures/zerohour/holo.tga
		blendFunc GL_ONE GL_ONE
		tcGen environment
		tcMod scroll 0 2.3
		rgbGen entity
	}
}

zerohour/spark
{
	nopicmip
	cull disable
	{
		clampmap textures/zerohour/spark.tga
		blendFunc GL_SRC_ALPHA GL_ONE
		rgbGen entity
		alphaGen entity
	}
}

zerohour/glow
{
	nopicmip
	cull disable
	{
		clampmap textures/zerohour/glow.tga
		blendFunc GL_ONE GL_ONE
		rgbGen entity
	}
}

zerohour/rewindBeam
{
	nopicmip
	cull disable
	{
		map textures/zerohour/beam.tga
		blendFunc GL_SRC_ALPHA GL_ONE
		tcMod scroll -4 0
		rgbGen entity
		alphaGen entity
	}
}

zerohour/laser
{
	nopicmip
	cull disable
	{
		map textures/zerohour/beam.tga
		blendFunc GL_ONE GL_ONE
		tcMod scroll -3 0
		rgbGen const ( 0.2 1 0.5 )
	}
}

zerohour/rain
{
	nopicmip
	cull disable
	{
		clampmap textures/zerohour/rain.tga
		blendFunc GL_ONE GL_ONE
		rgbGen vertex
	}
}

zerohour/bubble
{
	nopicmip
	cull disable
	{
		map textures/zerohour/bubble.tga
		blendFunc GL_ONE GL_ONE
		tcMod scale 2 2
		tcMod scroll .03 .05
		rgbGen wave sin .42 .1 0 .5
	}
	{
		map textures/zerohour/bubble.tga
		blendFunc GL_ONE GL_ONE
		tcGen environment
		tcMod scroll -.05 .02
		rgbGen const ( 0.4 0.4 0.4 )
	}
}

// Drawn over Quake 3's guns
zerohour/gunRewind
{
	{
		map textures/zerohour/circuit_glow.tga
		blendFunc GL_ONE GL_ONE
		tcGen environment
		tcMod scroll -.5 .1
		rgbGen const ( 0.15 0.75 0.9 )
	}
}

zerohour/gunCog
{
	{
		map textures/zerohour/brass.tga
		blendFunc GL_ONE GL_ONE
		tcGen environment
		tcMod rotate 60
		rgbGen const ( 0.8 0.55 0.2 )
	}
}

zerohour/gunBubble
{
	{
		map textures/zerohour/bubble.tga
		blendFunc GL_ONE GL_ONE
		tcGen environment
		tcMod scroll .1 .2
		rgbGen wave sin .75 .2 0 .7
	}
}

// ---- Models ----

zerohour/cogSteel
{
	cull disable
	{
		map textures/zerohour/spring.tga
		rgbGen lightingDiffuse
	}
}

zerohour/cogHot
{
	{
		map textures/zerohour/neon_amber.tga
	}
}

zerohour/brassModel
{
	{
		map textures/zerohour/brass.tga
		rgbGen lightingDiffuse
	}
}

zerohour/steelModel
{
	cull disable
	{
		map textures/zerohour/steel.tga
		rgbGen lightingDiffuse
	}
}

zerohour/droneEye
{
	{
		map textures/zerohour/glow.tga
		tcGen environment
		rgbGen const ( 0.2 1 0.5 )
	}
}

zerohour/cell_rewind
{
	{
		map textures/zerohour/neon_cyan.tga
		tcMod scroll 0 .5
	}
}

zerohour/cell_cog
{
	{
		map textures/zerohour/neon_amber.tga
		tcMod scroll 0 .5
	}
}

zerohour/cell_bubble
{
	{
		map textures/zerohour/neon_pink.tga
		tcMod scroll 0 .5
	}
}

// the shock waves and the lightning when the clock strikes
zerohour/wave
{
	nopicmip
	cull disable
	sort additive
	{
		map textures/zerohour/beam.tga
		blendFunc GL_ONE GL_ONE
		tcMod scroll -2 0
		rgbGen vertex
	}
}
