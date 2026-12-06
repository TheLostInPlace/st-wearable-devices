#ifndef WD_BROWNOUT_H
#define WD_BROWNOUT_H
#include "wd_hash.h"

// x wave hit start, y strength, written by wd_screen_strike.script
uniform float4	bus_wd_screen_brownout;

#define WD_BROWNOUT_FLASH	0.02
#define WD_BROWNOUT_FOLD	0.06
#define WD_BROWNOUT_GLOW	0.12
#define WD_BROWNOUT_LINE	0.012
#define WD_BROWNOUT_DOT		0.02
#define WD_BROWNOUT_RETRY	0.03
#define WD_BROWNOUT_BOOT	0.15
#define WD_BROWNOUT_REDRAW	0.5
#define WD_BROWNOUT_RING	float2( 0.04, 0.05 )
#define WD_BROWNOUT_RING_HZ	float2( 8.5, 6.0 )
#define WD_BROWNOUT_SETTLE	0.06
#define WD_BROWNOUT_JITTER	0.04

// How long a wave hit keeps the device down, the dark part grows with the hit's strength
float get_brownout_dark ( float k )
{
	return WD_BROWNOUT_FLASH + 0.4 + 0.35 * k;
}

float get_brownout_end ( float k )
{
	return get_brownout_dark( k ) + WD_BROWNOUT_BOOT + WD_BROWNOUT_REDRAW;
}

bool is_brownout_retry ( float s, float k )
{
	return abs( s - lerp( WD_BROWNOUT_FLASH, get_brownout_dark( k ), 0.55 ) ) < WD_BROWNOUT_RETRY;
}

// Raster width and height as shares of the panel, the vertical scan dies to a line, then the horizontal to a dot
// The failed restart opens one line, and the real one rings the deflection past full size before it settles
float2 get_brownout_raster ( float s, float k )
{
	float dark_end	= get_brownout_dark( k );
	float2 raster	= 1.0;
	if ( s >= dark_end )
	{
		float u		= s - dark_end;
		raster		= max( 0.0, 1.0 - exp( -u / WD_BROWNOUT_RING ) * cos( 6.2831853 * WD_BROWNOUT_RING_HZ * u ) );
	}
	else if ( is_brownout_retry( s, k ) )
	{
		raster		= float2( 1.0, WD_BROWNOUT_LINE );
	}
	else if ( s >= WD_BROWNOUT_FLASH )
	{
		float u		= s - WD_BROWNOUT_FLASH;
		raster.y	= lerp( 1.0, WD_BROWNOUT_LINE, smoothstep( 0.0, WD_BROWNOUT_FOLD, u ) );
		raster.x	= lerp( 1.0, WD_BROWNOUT_DOT, smoothstep( WD_BROWNOUT_FOLD, 2.0 * WD_BROWNOUT_FOLD, u ) );
	}
	return raster;
}

// Sync loss while the scan collapses, restarts and rings out
float get_brownout_unrest ( float s, float k )
{
	float dark_end	= get_brownout_dark( k );
	float u		= s - WD_BROWNOUT_FLASH;
	float fold	= u >= 0.0 && u < 2.0 * WD_BROWNOUT_FOLD ? 1.0 : 0.0;
	float retry	= is_brownout_retry( s, k ) ? 1.0 : 0.0;
	float ring	= s >= dark_end ? exp( -(s - dark_end) / WD_BROWNOUT_SETTLE ) : 0.0;
	return max( max( fold, retry ), ring );
}

// The ring throws the raster past the glass and the bezel hides what lands outside it
void clip_brownout_overscan ( float2 glass, float2 picture )
{
	float4 down	= bus_wd_screen_brownout;
	float s		= timers.x - down.x;
	[branch] if ( down.y > 0.0 && s >= get_brownout_dark( down.y ) && s < get_brownout_end( down.y ) )
		clip( all( picture == saturate( picture ) ) && any( glass != saturate( glass ) ) ? -1.0 : 1.0 );
}

// Where a raster point lands during a wave hit, pulled toward the centre and shaken sideways by the lost sync
float2 get_brownout_position ( float2 p, float2 centre, float2 size )
{
	float4 down	= bus_wd_screen_brownout;
	float s		= timers.x - down.x;
	[branch] if ( down.y > 0.0 && s >= 0.0 && s < get_brownout_end( down.y ) )
	{
		float shake	= ((wd_hash( (uint)( timers.x * 60.0 ) ^ asuint( down.x ) ) & 65535u) / 65535.0 - 0.5) * WD_BROWNOUT_JITTER;
		p		= centre + (p - centre) * get_brownout_raster( s, down.y ) + float2( shake * get_brownout_unrest( s, down.y ) * size.x, 0.0 );
	}
	return p;
}

#endif
