// Shaders (materials) used by the minimods code.
// Only textures that ship with Quake 3 are used, so nothing extra is needed.

// Antigravity gun: green shimmer drawn over a player whose gravity is flipped
minimods/antigravShell
{
	deformVertexes wave 100 sin 3 0 0 0
	{
		map textures/effects/envmapbfg.tga
		blendfunc GL_ONE GL_ONE
		tcGen environment
		tcMod rotate 30
		tcMod scroll 1 .1
	}
}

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
