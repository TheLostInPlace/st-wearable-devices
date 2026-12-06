#include "common.h"
#include "wd_occlude.h"
#include "wd_crt_input.h"
#include "wd_screen_fx.h"

#define SCAN_FADE_START	0.5
#define SCAN_FADE_END	0.75
#define MASK_FADE_START	0.45
#define MASK_FADE_END	0.65
#define PANEL_TAP_REACH	4.0

float3 crt_pattern ( float2 grid )
{
	float2 gx	= ddx( grid );
	float2 gy	= ddy( grid );
	float2 fw	= sqrt( gx * gx + gy * gy );
	float scan_k	= SCAN_STRENGTH * (1.0 - smoothstep( SCAN_FADE_START, SCAN_FADE_END, fw.y ));
	float mask_k	= MASK_STRENGTH * (1.0 - smoothstep( MASK_FADE_START, MASK_FADE_END, max( fw.x, fw.y ) ));

	float scan	= sin( grid.y * 3.14159265 ) * 0.5 + 0.5;
	scan		= lerp( 1.0, scan, scan_k );

	float2 cell	= floor( grid );
	float idx	= fmod( cell.y * 2.0 + cell.x + 8192.0, 4.0 );
	float3 mask	= float3( idx < 0.5, idx >= 0.5 && idx < 1.5, idx >= 1.5 && idx < 2.5 );
	mask		= lerp( float3(1.0, 1.0, 1.0), mask, mask_k );

	float boost	= min( BRIGHT_CAP, 1.0 / ((1.0 - mask_k * 0.75) * (1.0 - scan_k * 0.5)) );

	return scan * mask * boost;
}

#ifndef WD_CRT_SAMPLE
static const float2 PANEL_TAPS[4] = { float2( -0.125, -0.375 ), float2( 0.375, -0.125 ), float2( 0.125, 0.375 ), float2( -0.375, 0.125 ) };

float2 clamp_footprint ( float2 step, float2 size )
{
	float texels	= length( step * size );
	return texels > PANEL_TAP_REACH ? step * (PANEL_TAP_REACH / texels) : step;
}

float4 sample_panel_texel ( ui_vert_out I )
{
	float2 dx	= ddx( I.tc0 );
	float2 dy	= ddy( I.tc0 );
	uint width, height, levels;
	s_base.GetDimensions( 0, width, height, levels );
	float4 texel;
	[branch]
	if ( levels > 1 )
	{
		texel	= s_base.SampleGrad( smp_base, I.tc0, dx, dy );
	}
	else
	{
		float2 size	= float2( width, height );
		dx		= clamp_footprint( dx, size );
		dy		= clamp_footprint( dy, size );
		float4 sum	= 0.0;
		[unroll]
		for ( uint tap = 0u; tap < 4u; ++tap )
		{
			float4 hit	= s_base.SampleLevel( smp_base, I.tc0 + PANEL_TAPS[tap].x * dx + PANEL_TAPS[tap].y * dy, 0 );
			sum		+= float4( hit.rgb * hit.a, hit.a );
		}
		texel	= float4( sum.rgb / max( sum.a, 1e-6 ), sum.a * 0.25 );
	}
#ifdef WD_GREYSCALE
	texel.rgb	= dot( texel.rgb, float3( 0.299, 0.587, 0.114 ) );
#endif
	return texel * I.c;
}
#define WD_CRT_SAMPLE(I) sample_panel_texel( I )
#endif

#include "wd_crt_field.h"

#ifdef WD_ARC_FIELD
#define WD_GHOST_FIT	0.3

// Psy double vision, a faint copy of each item drifts within a share of its own size as psy health drops
// The backdrop filling the panel keeps one image, its copy would only cut a seam at the edge
float4 wd_psy_ghost ( ui_vert_out I, float4 r, float2 nx, float2 ny, float2 tx, float2 ty )
{
	float drop	= bus_wd_screen_interference.z;
	float k		= smoothstep( 0.1, 0.8, drop );
	[branch]
	if ( k > 0.0 )
	{
		float det	= nx.x * ny.y - ny.x * nx.y;
		det		= abs( det ) < 1e-12 ? 1e-12 : det;
		float4 rect	= wd_picture_rect( I );
		float2 extent	= rect.zw - rect.xy;
		float tex_det	= tx.x * ty.y - ty.x * tx.y;
		float covers	= abs( extent.x * extent.y * det / (abs( tex_det ) < 1e-20 ? 1e-20 : tex_det) );
		float2 texel;
		s_base.GetDimensions( texel.x, texel.y );
		texel		= 1.0 / texel;
		// the item's size in panel fractions, the UI quads sit square to the panel
		float2 per_tc	= float2( length( float2( nx.x, ny.x ) ), length( float2( nx.y, ny.y ) ) )
				/ max( float2( length( float2( tx.x, ty.x ) ), length( float2( tx.y, ty.y ) ) ), 1e-12 );
		float2 fit	= WD_GHOST_FIT * extent * per_tc;
		float2 shift	= clamp( get_psy_ghost_shift( drop ), -fit, fit );
		ui_vert_out J	= I;
		J.panel		= I.panel - shift * PANEL_SIZE;
		float4 ghost	= wd_bent_sample( J, I.tc0 - wd_panel_step( shift, nx, ny, tx, ty, det ), rect, texel );
		// a copy that lands off the item's own quad cannot be drawn, so the item keeps its full weight there
		float w		= covers > WD_BACKDROP_SHARE ? 0.0 : bus_wd_screen_tuning.z * k * ghost.a;
		float a		= lerp( r.a, ghost.a, w );
		r		= float4( lerp( r.rgb * r.a, ghost.rgb * ghost.a, w ) / max( a, 1e-6 ), a );
	}
	return r;
}
#endif

float4 	main ( ui_vert_out I )	: SV_Target
{
	wd_occlude( I.cpos );
	float2 raw	= (I.panel - PANEL_ORIGIN) / PANEL_SIZE;
	float2 norm	= saturate( raw );
	float2 grid	= I.metric / CRT_PITCH;
#if defined(SHADER_BUS) && SHADER_BUS >= 7
	float2 unit	= float2( length( mul( (float3x3)m_W, float3( 1, 0, 0 ) ) ), length( mul( (float3x3)m_W, float3( 0, 1, 0 ) ) ) );
	clip_brownout_overscan( (I.metric / unit - PANEL_ORIGIN) / PANEL_SIZE, raw );
#endif
#ifdef WD_ARC_FIELD
	float4 r	= wd_field_sample( I, raw, norm, grid );
	r		= wd_psy_ghost( I, r, ddx( raw ), ddy( raw ), ddx( I.tc0 ), ddy( I.tc0 ) );
#else
	float4 r	= WD_CRT_SAMPLE( I );
#endif
	r.rgb		*= crt_pattern( grid );

	float vig	= pow( saturate( 16.0 * norm.x * (1.0 - norm.x) * norm.y * (1.0 - norm.y) ), 0.25 );
	r.rgb		*= lerp( 1.0, vig, EDGE_FADE );

	r.rgb		= apply_screen_fx( r.rgb, norm, grid, I.panel, true );
	return r;
}
