// Zero G. The pictures are made by src/zerog/tools/make_assets.py

// Stars, a gas cloud, and a planet beyond the big window
textures/zerog/sky
{
	qer_editorimage env/zerog_ft.jpg
	surfaceparm noimpact
	surfaceparm nolightmap
	surfaceparm sky
	q3map_lightRGB .55 .65 1
	q3map_skyLight 70 3
	q3map_sun 1 .88 .68 120 -155 33
	skyparms env/zerog - -
}

// You see through it both ways. A shot stops at it
textures/zerog/glass
{
	qer_editorimage textures/zerog/glass.tga
	surfaceparm trans
	surfaceparm nolightmap
	surfaceparm nomarks
	qer_trans .4
	{
		map textures/zerog/glass.tga
		blendFunc GL_ONE GL_ONE
	}
	{
		map textures/zerog/swirl.tga
		blendFunc GL_ONE GL_ONE
		rgbGen const ( .045 .06 .075 )
		tcGen environment
	}
}

textures/zerog/lamp
{
	qer_editorimage textures/zerog/lamp.tga
	q3map_lightRGB .86 .94 1
	q3map_surfacelight 1500
	surfaceparm nomarks
	surfaceparm nolightmap
	{
		map textures/zerog/lamp.tga
	}
}

// What shows the way of the shaft: the colour comes from the game (CG_GravLamp)
textures/zerog/gravlamp
{
	qer_editorimage textures/zerog/lamp.tga
	surfaceparm nomarks
	surfaceparm nolightmap
	{
		map textures/zerog/lampwhite.tga
		rgbGen entity
	}
}

textures/zerog/gravarrow
{
	qer_editorimage textures/zerog/e128.tga
	surfaceparm nomarks
	surfaceparm nolightmap
	surfaceparm nonsolid
	surfaceparm trans
	{
		map textures/zerog/gravarrow.tga
		blendFunc GL_ONE GL_ONE
		rgbGen entity
	}
}

// Blue cells, with the stars in them
textures/zerog/solar
{
	qer_editorimage textures/zerog/solar.tga
	{
		map $lightmap
		rgbGen identity
	}
	{
		map textures/zerog/solar.tga
		blendFunc GL_DST_COLOR GL_ZERO
		rgbGen identity
	}
	{
		map textures/zerog/swirl.tga
		blendFunc GL_ONE GL_ONE
		tcGen environment
		rgbGen const ( .07 .12 .25 )
	}
}

// ------ cyan
textures/zerog/line_cyan
{
	qer_editorimage textures/zerog/line_cyan.tga
	q3map_lightRGB 0.15 0.85 1.00
	q3map_surfacelight 700
	surfaceparm nomarks
	surfaceparm nolightmap
	{
		map textures/zerog/line_cyan.tga
	}
}

// arrows that lead to the cyan floor
textures/zerog/chev_cyan
{
	qer_editorimage textures/zerog/e128.tga
	q3map_lightRGB 0.15 0.85 1.00
	q3map_surfacelight 90
	surfaceparm nomarks
	{
		map $lightmap
		rgbGen identity
	}
	{
		map textures/zerog/chev_cyan.tga
		blendFunc GL_DST_COLOR GL_ZERO
		rgbGen identity
	}
	{
		map textures/zerog/chevglow_cyan.tga
		blendFunc GL_ONE GL_ONE
		tcMod scroll 0 .6
	}
	{
		map textures/zerog/chevside_cyan.tga
		blendFunc GL_ONE GL_ONE
	}
}

// ------ orange
textures/zerog/line_orange
{
	qer_editorimage textures/zerog/line_orange.tga
	q3map_lightRGB 1.00 0.45 0.10
	q3map_surfacelight 700
	surfaceparm nomarks
	surfaceparm nolightmap
	{
		map textures/zerog/line_orange.tga
	}
}

// arrows that lead to the orange floor
textures/zerog/chev_orange
{
	qer_editorimage textures/zerog/e128.tga
	q3map_lightRGB 1.00 0.45 0.10
	q3map_surfacelight 90
	surfaceparm nomarks
	{
		map $lightmap
		rgbGen identity
	}
	{
		map textures/zerog/chev_orange.tga
		blendFunc GL_DST_COLOR GL_ZERO
		rgbGen identity
	}
	{
		map textures/zerog/chevglow_orange.tga
		blendFunc GL_ONE GL_ONE
		tcMod scroll 0 .6
	}
	{
		map textures/zerog/chevside_orange.tga
		blendFunc GL_ONE GL_ONE
	}
}

// ------ green
textures/zerog/line_green
{
	qer_editorimage textures/zerog/line_green.tga
	q3map_lightRGB 0.25 1.00 0.40
	q3map_surfacelight 700
	surfaceparm nomarks
	surfaceparm nolightmap
	{
		map textures/zerog/line_green.tga
	}
}

// arrows that lead to the green floor
textures/zerog/chev_green
{
	qer_editorimage textures/zerog/e128.tga
	q3map_lightRGB 0.25 1.00 0.40
	q3map_surfacelight 90
	surfaceparm nomarks
	{
		map $lightmap
		rgbGen identity
	}
	{
		map textures/zerog/chev_green.tga
		blendFunc GL_DST_COLOR GL_ZERO
		rgbGen identity
	}
	{
		map textures/zerog/chevglow_green.tga
		blendFunc GL_ONE GL_ONE
		tcMod scroll 0 .6
	}
	{
		map textures/zerog/chevside_green.tga
		blendFunc GL_ONE GL_ONE
	}
}

// ------ pink
textures/zerog/line_pink
{
	qer_editorimage textures/zerog/line_pink.tga
	q3map_lightRGB 1.00 0.20 0.65
	q3map_surfacelight 700
	surfaceparm nomarks
	surfaceparm nolightmap
	{
		map textures/zerog/line_pink.tga
	}
}

// arrows that lead to the pink floor
textures/zerog/chev_pink
{
	qer_editorimage textures/zerog/e128.tga
	q3map_lightRGB 1.00 0.20 0.65
	q3map_surfacelight 90
	surfaceparm nomarks
	{
		map $lightmap
		rgbGen identity
	}
	{
		map textures/zerog/chev_pink.tga
		blendFunc GL_DST_COLOR GL_ZERO
		rgbGen identity
	}
	{
		map textures/zerog/chevglow_pink.tga
		blendFunc GL_ONE GL_ONE
		tcMod scroll 0 .6
	}
	{
		map textures/zerog/chevside_pink.tga
		blendFunc GL_ONE GL_ONE
	}
}

// ------ yellow
textures/zerog/line_yellow
{
	qer_editorimage textures/zerog/line_yellow.tga
	q3map_lightRGB 1.00 0.85 0.20
	q3map_surfacelight 700
	surfaceparm nomarks
	surfaceparm nolightmap
	{
		map textures/zerog/line_yellow.tga
	}
}

// arrows that lead to the yellow floor
textures/zerog/chev_yellow
{
	qer_editorimage textures/zerog/e128.tga
	q3map_lightRGB 1.00 0.85 0.20
	q3map_surfacelight 90
	surfaceparm nomarks
	{
		map $lightmap
		rgbGen identity
	}
	{
		map textures/zerog/chev_yellow.tga
		blendFunc GL_DST_COLOR GL_ZERO
		rgbGen identity
	}
	{
		map textures/zerog/chevglow_yellow.tga
		blendFunc GL_ONE GL_ONE
		tcMod scroll 0 .6
	}
	{
		map textures/zerog/chevside_yellow.tga
		blendFunc GL_ONE GL_ONE
	}
}

// ------ violet
textures/zerog/line_violet
{
	qer_editorimage textures/zerog/line_violet.tga
	q3map_lightRGB 0.55 0.40 1.00
	q3map_surfacelight 700
	surfaceparm nomarks
	surfaceparm nolightmap
	{
		map textures/zerog/line_violet.tga
	}
}

// arrows that lead to the violet floor
textures/zerog/chev_violet
{
	qer_editorimage textures/zerog/e128.tga
	q3map_lightRGB 0.55 0.40 1.00
	q3map_surfacelight 90
	surfaceparm nomarks
	{
		map $lightmap
		rgbGen identity
	}
	{
		map textures/zerog/chev_violet.tga
		blendFunc GL_DST_COLOR GL_ZERO
		rgbGen identity
	}
	{
		map textures/zerog/chevglow_violet.tga
		blendFunc GL_ONE GL_ONE
		tcMod scroll 0 .6
	}
	{
		map textures/zerog/chevside_violet.tga
		blendFunc GL_ONE GL_ONE
	}
}

textures/zerog/pad_cyan
{
	qer_editorimage textures/zerog/e128.tga
	q3map_lightRGB 0.15 0.85 1
	q3map_surfacelight 260
	surfaceparm nodamage
	surfaceparm nomarks
	{
		map $lightmap
		rgbGen identity
	}
	{
		map textures/zerog/pad_cyan.tga
		blendFunc GL_DST_COLOR GL_ZERO
		rgbGen identity
	}
	{
		clampmap textures/zerog/padglow_cyan.tga
		blendFunc GL_ONE GL_ONE
		rgbGen wave sin .9 .1 0 1.4
	}
}

textures/zerog/pad_orange
{
	qer_editorimage textures/zerog/e128.tga
	q3map_lightRGB 1 0.45 0.1
	q3map_surfacelight 260
	surfaceparm nodamage
	surfaceparm nomarks
	{
		map $lightmap
		rgbGen identity
	}
	{
		map textures/zerog/pad_orange.tga
		blendFunc GL_DST_COLOR GL_ZERO
		rgbGen identity
	}
	{
		clampmap textures/zerog/padglow_orange.tga
		blendFunc GL_ONE GL_ONE
		rgbGen wave sin .9 .1 0 1.4
	}
}

textures/zerog/pad_green
{
	qer_editorimage textures/zerog/e128.tga
	q3map_lightRGB 0.25 1 0.4
	q3map_surfacelight 260
	surfaceparm nodamage
	surfaceparm nomarks
	{
		map $lightmap
		rgbGen identity
	}
	{
		map textures/zerog/pad_green.tga
		blendFunc GL_DST_COLOR GL_ZERO
		rgbGen identity
	}
	{
		clampmap textures/zerog/padglow_green.tga
		blendFunc GL_ONE GL_ONE
		rgbGen wave sin .9 .1 0 1.4
	}
}

textures/zerog/pad_pink
{
	qer_editorimage textures/zerog/e128.tga
	q3map_lightRGB 1 0.2 0.65
	q3map_surfacelight 260
	surfaceparm nodamage
	surfaceparm nomarks
	{
		map $lightmap
		rgbGen identity
	}
	{
		map textures/zerog/pad_pink.tga
		blendFunc GL_DST_COLOR GL_ZERO
		rgbGen identity
	}
	{
		clampmap textures/zerog/padglow_pink.tga
		blendFunc GL_ONE GL_ONE
		rgbGen wave sin .9 .1 0 1.4
	}
}

textures/zerog/pad_yellow
{
	qer_editorimage textures/zerog/e128.tga
	q3map_lightRGB 1 0.85 0.2
	q3map_surfacelight 260
	surfaceparm nodamage
	surfaceparm nomarks
	{
		map $lightmap
		rgbGen identity
	}
	{
		map textures/zerog/pad_yellow.tga
		blendFunc GL_DST_COLOR GL_ZERO
		rgbGen identity
	}
	{
		clampmap textures/zerog/padglow_yellow.tga
		blendFunc GL_ONE GL_ONE
		rgbGen wave sin .9 .1 0 1.4
	}
}

textures/zerog/pad_violet
{
	qer_editorimage textures/zerog/e128.tga
	q3map_lightRGB 0.55 0.4 1
	q3map_surfacelight 260
	surfaceparm nodamage
	surfaceparm nomarks
	{
		map $lightmap
		rgbGen identity
	}
	{
		map textures/zerog/pad_violet.tga
		blendFunc GL_DST_COLOR GL_ZERO
		rgbGen identity
	}
	{
		clampmap textures/zerog/padglow_violet.tga
		blendFunc GL_ONE GL_ONE
		rgbGen wave sin .9 .1 0 1.4
	}
}

textures/zerog/pad_white
{
	qer_editorimage textures/zerog/e128.tga
	q3map_lightRGB .8 .95 1
	q3map_surfacelight 260
	surfaceparm nodamage
	surfaceparm nomarks
	{
		map $lightmap
		rgbGen identity
	}
	{
		map textures/zerog/pad_white.tga
		blendFunc GL_DST_COLOR GL_ZERO
		rgbGen identity
	}
	{
		clampmap textures/zerog/padglow_white.tga
		blendFunc GL_ONE GL_ONE
		rgbGen wave sin .9 .1 0 1.4
	}
}

// ------ effects
zerog/glow
{
	cull disable
	{
		clampmap textures/zerog/glow.tga
		blendFunc GL_ONE GL_ONE
		rgbGen vertex
	}
}
zerog/spark
{
	cull disable
	{
		clampmap textures/zerog/spark.tga
		blendFunc GL_ONE GL_ONE
		rgbGen vertex
	}
}
zerog/dust
{
	cull disable
	{
		clampmap textures/zerog/spark.tga
		blendFunc GL_ONE GL_ONE
		rgbGen vertex
	}
}
zerog/beam
{
	cull disable
	{
		map textures/zerog/beam.tga
		blendFunc GL_ONE GL_ONE
		rgbGen vertex
		tcMod scroll 1.5 0
	}
}
zerog/ring
{
	cull disable
	{
		map textures/zerog/lampwhite.tga
		blendFunc GL_ONE GL_ONE
		rgbGen entity
	}
}
// the edge of a gravity well: things bend round it
zerog/well
{
	cull disable
	{
		map textures/zerog/swirl.tga
		blendFunc GL_ONE GL_ONE
		rgbGen entity
		tcMod scroll .9 .4
	}
	{
		map textures/zerog/swirl.tga
		blendFunc GL_ONE GL_ONE
		rgbGen const ( .3 .2 .5 )
		tcGen environment
		tcMod rotate 190
	}
}
// and its middle: nothing at all
zerog/hole
{
	{
		map textures/zerog/lampwhite.tga
		rgbGen const ( 0 0 0 )
	}
}
// the heart of the reactor
zerog/heart
{
	{
		map textures/zerog/heart.tga
		rgbGen entity
		tcMod scroll .13 .31
	}
	{
		map textures/zerog/swirl.tga
		blendFunc GL_ONE GL_ONE
		rgbGen entity
		tcMod scroll -.5 .2
	}
}
// somebody who falls the other way
zerog/flipShell
{
	deformVertexes wave 100 sin 1.5 0 0 0
	{
		map textures/zerog/shell.tga
		blendFunc GL_ONE GL_ONE
		rgbGen const ( .15 .8 .6 )
		tcMod scroll 0 -1.6
	}
}
// and somebody who's far too heavy
zerog/heavyShell
{
	deformVertexes wave 100 sin 1.5 0 0 0
	{
		map textures/zerog/shell.tga
		blendFunc GL_ONE GL_ONE
		rgbGen const ( 1 .6 .1 )
		tcMod scroll 0 2.2
	}
}

zerog/gunFlip
{
	{
		map textures/zerog/swirl.tga
		blendFunc GL_ONE GL_ONE
		rgbGen const ( .12 .75 .6 )
		tcGen environment
		tcMod scroll .3 .5
	}
	{
		map textures/zerog/lampwhite.tga
		blendFunc GL_DST_COLOR GL_ONE
		rgbGen const ( 0.10 0.60 0.48 )
	}
}
zerog/cell_flip
{
	{
		map textures/zerog/heart.tga
		rgbGen const ( 0.14 0.90 0.72 )
		tcMod scroll .1 .4
	}
}

zerog/gunWell
{
	{
		map textures/zerog/swirl.tga
		blendFunc GL_ONE GL_ONE
		rgbGen const ( .5 .22 1 )
		tcGen environment
		tcMod scroll .3 .5
	}
	{
		map textures/zerog/lampwhite.tga
		blendFunc GL_DST_COLOR GL_ONE
		rgbGen const ( 0.40 0.18 0.80 )
	}
}
zerog/cell_well
{
	{
		map textures/zerog/heart.tga
		rgbGen const ( 0.60 0.26 1.00 )
		tcMod scroll .1 .4
	}
}

zerog/gunAnchor
{
	{
		map textures/zerog/swirl.tga
		blendFunc GL_ONE GL_ONE
		rgbGen const ( 1 .55 .08 )
		tcGen environment
		tcMod scroll .3 .5
	}
	{
		map textures/zerog/lampwhite.tga
		blendFunc GL_DST_COLOR GL_ONE
		rgbGen const ( 0.80 0.44 0.06 )
	}
}
zerog/cell_anchor
{
	{
		map textures/zerog/heart.tga
		rgbGen const ( 1.00 0.66 0.10 )
		tcMod scroll .1 .4
	}
}

zerog/cellMetal
{
	{
		map textures/zerog/frame.tga
		rgbGen lightingDiffuse
	}
}

icons/iconw_flip
{
	nopicmip
	{
		clampmap icons/iconw_flip.tga
		blendFunc GL_SRC_ALPHA GL_ONE_MINUS_SRC_ALPHA
		rgbGen identityLighting
		alphaGen vertex
	}
}

icons/iconw_well
{
	nopicmip
	{
		clampmap icons/iconw_well.tga
		blendFunc GL_SRC_ALPHA GL_ONE_MINUS_SRC_ALPHA
		rgbGen identityLighting
		alphaGen vertex
	}
}

icons/iconw_anchor
{
	nopicmip
	{
		clampmap icons/iconw_anchor.tga
		blendFunc GL_SRC_ALPHA GL_ONE_MINUS_SRC_ALPHA
		rgbGen identityLighting
		alphaGen vertex
	}
}

// the lines on floors and walls: the same as line_ and hatch, but nothing to trip over
textures/zerog/strip_cyan
{
	qer_editorimage textures/zerog/line_cyan.tga
	q3map_lightRGB 0.15 0.85 1.00
	q3map_surfacelight 700
	surfaceparm nomarks
	surfaceparm nonsolid
	surfaceparm nolightmap
	{
		map textures/zerog/line_cyan.tga
	}
}

textures/zerog/strip_orange
{
	qer_editorimage textures/zerog/line_orange.tga
	q3map_lightRGB 1.00 0.45 0.10
	q3map_surfacelight 700
	surfaceparm nomarks
	surfaceparm nonsolid
	surfaceparm nolightmap
	{
		map textures/zerog/line_orange.tga
	}
}

textures/zerog/strip_green
{
	qer_editorimage textures/zerog/line_green.tga
	q3map_lightRGB 0.25 1.00 0.40
	q3map_surfacelight 700
	surfaceparm nomarks
	surfaceparm nonsolid
	surfaceparm nolightmap
	{
		map textures/zerog/line_green.tga
	}
}

textures/zerog/strip_pink
{
	qer_editorimage textures/zerog/line_pink.tga
	q3map_lightRGB 1.00 0.20 0.65
	q3map_surfacelight 700
	surfaceparm nomarks
	surfaceparm nonsolid
	surfaceparm nolightmap
	{
		map textures/zerog/line_pink.tga
	}
}

textures/zerog/strip_yellow
{
	qer_editorimage textures/zerog/line_yellow.tga
	q3map_lightRGB 1.00 0.85 0.20
	q3map_surfacelight 700
	surfaceparm nomarks
	surfaceparm nonsolid
	surfaceparm nolightmap
	{
		map textures/zerog/line_yellow.tga
	}
}

textures/zerog/strip_violet
{
	qer_editorimage textures/zerog/line_violet.tga
	q3map_lightRGB 0.55 0.40 1.00
	q3map_surfacelight 700
	surfaceparm nomarks
	surfaceparm nonsolid
	surfaceparm nolightmap
	{
		map textures/zerog/line_violet.tga
	}
}

textures/zerog/striphatch
{
	qer_editorimage textures/zerog/hatch.tga
	surfaceparm nomarks
	surfaceparm nonsolid
	{
		map $lightmap
		rgbGen identity
	}
	{
		map textures/zerog/hatch.tga
		blendFunc GL_DST_COLOR GL_ZERO
		rgbGen identity
	}
}
