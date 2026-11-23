#ifndef WD_SCREEN_FX_H
#define WD_SCREEN_FX_H

#if defined(SHADER_BUS) && SHADER_BUS >= 7
#include "wd_hash.h"

// x interference level on every screen, y navigation jam, written by wd_screen_fx.script
uniform float4	bus_wd_screen_interference;
uniform float4	bus_engine_sun_los;

#define WD_GLARE_F0		0.04
#define WD_GLARE_HAZE	0.05
#define WD_GLARE_GLOSS	64.0

#define WD_JAM_STREAK	5.0
#define WD_JAM_BAND		10.0
#define WD_JAM_SWEEP_SLOW	2.5
#define WD_JAM_SWEEP_FAST	0.7
#define WD_JAM_LOCK_LOSS	0.6

float wd_rand ( uint v )
{
	return (wd_hash( v ) & 65535u) / 65535.0;
}

// Streaked static in bands that cover more of the box as the jam grows, a sweep that speeds up near the source
// roll adds the sweep and the dropouts, which need the screen's own panel frame
float3 apply_jam ( float3 rgb, float jam, float2 norm, float2 grid, bool roll )
{
	uint2 cell	= (uint2)( floor( grid ) + 8192.0 );
	uint row	= wd_hash( cell.y ^ wd_hash( (uint)( timers.x * 30.0 ) ) );
	float fine	= wd_rand( cell.x ^ row ) - 0.5;
	float streak	= wd_rand( (uint)( cell.x / WD_JAM_STREAK ) ^ row ^ 0x5bd1u ) - 0.5;
	float noise	= lerp( fine, streak, 0.6 );

	uint band	= (uint)( cell.y / WD_JAM_BAND );
	float banded	= wd_rand( band * 7919u ^ wd_hash( (uint)( timers.x * 8.0 ) ) ) < smoothstep( 0.0, 0.85, jam ) ? 1.0 : 0.25;
	float strength	= (0.15 + 0.45 * jam) * banded;
	float dim	= 0.35 * jam * banded;
	float front	= 0.0;
	if ( roll )
	{
		float behind	= frac( timers.x / lerp( WD_JAM_SWEEP_SLOW, WD_JAM_SWEEP_FAST, jam ) - norm.y );
		strength	*= 1.0 + 1.5 * exp( -behind * 12.0 );
		front		= 0.35 * jam * exp( -behind * behind * 3000.0 );
		float lost	= wd_rand( wd_hash( (uint)( timers.x * 4.0 ) ) ^ 0x2c1bu ) < (jam - WD_JAM_LOCK_LOSS) * 0.5 ? 1.0 : 0.0;
		dim		= lerp( dim, 0.8, lost );
		strength	= lerp( strength, 0.6, lost );
	}
	return max( 0.0, rgb * (1.0 - dim) + noise * strength + front );
}

// roll adds the hum bar and the torn rows, which need the screen's own panel frame
float3 apply_interference ( float3 rgb, float level, float2 norm, float2 grid, bool roll )
{
	uint2 cell	= (uint2)( floor( grid ) + 8192.0 );
	uint row	= wd_hash( cell.y ^ wd_hash( (uint)( timers.x * 30.0 ) ) );
	if ( roll )
	{
		float phase	= frac( norm.y - timers.x * 0.27 ) - 0.5;
		float bar	= exp( -phase * phase * 60.0 );
		float tear	= (row >> 16u) / 65535.0 > 1.0 - 0.03 * level ? 0.45 : 1.0;
		rgb		*= (1.0 - 0.4 * level * bar) * lerp( 1.0, tear, level );
	}
	float snow	= (wd_hash( cell.x ^ row ) & 65535u) / 65535.0 - 0.5;
	return max( 0.0, rgb + snow * 0.3 * level );
}

float3 get_sun_glare ( float2 panel )
{
	float3 view	= normalize( mul( m_WV, float4( panel, 0.0, 1.0 ) ) );
	float3 n	= normalize( cross( mul( m_WV, float4( 1.0, 0.0, 0.0, 0.0 ) ), mul( m_WV, float4( 0.0, 1.0, 0.0, 0.0 ) ) ) );
	n		= dot( n, view ) > 0.0 ? -n : n;
	float3 to_sun	= -L_sun_dir_e;
	float lit	= saturate( dot( n, to_sun ) );
	float3 glare	= 0.0;
	[branch] if ( lit > 0.0 )
	{
		float facing	= saturate( dot( n, -view ) );
		float fresnel	= WD_GLARE_F0 + (1.0 - WD_GLARE_F0) * pow( 1.0 - facing, 5.0 );
		float lobe	= pow( saturate( dot( reflect( view, n ), to_sun ) ), WD_GLARE_GLOSS ) * (WD_GLARE_GLOSS + 2.0) / 6.2831853;
		glare		= L_sun_color * lit * (WD_GLARE_HAZE + fresnel * lobe);
	}
	return glare;
}

float3 apply_screen_fx ( float3 rgb, float2 norm, float2 grid, float2 panel, bool roll )
{
	float level	= bus_wd_screen_interference.x;
#ifdef WD_NAV_JAM
	[branch] if ( bus_wd_screen_interference.y > 0.0 )
		rgb		= apply_jam( rgb, bus_wd_screen_interference.y, norm, grid, roll );
#endif
	[branch] if ( level > 0.0 )
		rgb		= apply_interference( rgb, level, norm, grid, roll );
	[branch] if ( bus_engine_sun_los.x > 0.5 )
		rgb		+= get_sun_glare( panel );
	return rgb;
}
#else
float3 apply_screen_fx ( float3 rgb, float2 norm, float2 grid, float2 panel, bool roll )
{
	return rgb;
}
#endif

#endif
