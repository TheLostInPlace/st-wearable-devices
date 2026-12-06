#ifndef WD_SCREEN_FX_H
#define WD_SCREEN_FX_H

#if defined(SHADER_BUS) && SHADER_BUS >= 7
#include "wd_hash.h"
#include "wd_brownout.h"

// x emission, y navigation jam, z psy health lost, written by wd_screen_fx.script
uniform float4	bus_wd_screen_interference;
// x strike start, y strength, z flicker start, w flicker strength, written by wd_screen_strike.script
uniform float4	bus_wd_screen_strike;
// xyz world direction to the strike or zero without a side, w degauss start
uniform float4	bus_wd_screen_strike_dir;
// xyz view direction the magnetisation centres on, w magnetisation
uniform float4	bus_wd_screen_strike_mag;
// x psy heartbeat seconds, y psy screen weight, z double vision weight, w double vision reach, from wd_interference_config.script
uniform float4	bus_wd_screen_tuning;
uniform float4	bus_engine_sun_los;

#ifdef PANEL_SIZE
#define WD_PANEL_SIZE	PANEL_SIZE
#else
#define WD_PANEL_SIZE	float2( 1.0, 1.0 )
#endif

#define WD_GLARE_F0		0.04
#define WD_GLARE_HAZE	0.05
#define WD_GLARE_GLOSS	64.0

#define WD_JAM_STREAK	5.0
#define WD_JAM_BAND		10.0
#define WD_JAM_SWEEP_SLOW	2.5
#define WD_JAM_SWEEP_FAST	0.7
#define WD_JAM_LOCK_LOSS	0.6
#define WD_STRIKE_LIFE		4.0
#define WD_FLICKER_LIFE		0.5
#define WD_SWIRL_WOBBLE		43.982297
#define WD_DEGAUSS_LIFE		2.5
#define WD_BROWNOUT_PEAK	3.0
#define WD_BROWNOUT_TEAR	0.2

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

float3 wd_hue ( float h )
{
	h		= frac( h ) * 6.0;
	return saturate( float3( abs( h - 3.0 ) - 1.0, 2.0 - abs( h - 2.0 ), 2.0 - abs( h - 4.0 ) ) );
}

// A strike blacks the screen out for a moment, then it comes back with a static surge, an overshoot and a warm afterglow
// k is the strike strength, a flicker is a static burst with a faint cold tint and no blackout
void get_strike_dip ( float s, float k, float f, float fk, out float dip, out float gain, out float3 glow )
{
	dip		= 1.0;
	gain		= 1.0;
	glow		= 0.0;
	[branch] if ( k > 0.0 && s >= 0.0 && s < WD_STRIKE_LIFE )
	{
		float a		= s - (0.03 + 0.07 * k);
		[flatten] if ( a < 0.0 )
		{
			dip	= 0.04;
			gain	= 1.5 + 1.5 * k;
		}
		else
		{
			dip	= 0.04 + 0.96 * (1.0 - exp( -a / (0.08 + 0.08 * k) )) + 0.07 * k * exp( -pow( (a - 0.3) / 0.12, 2.0 ) );
			gain	= 1.0 + 1.5 * k * exp( -a / 0.2 );
			glow	= 0.08 * k * exp( -a / 0.3 ) * float3( 1.0, 0.8, 0.55 );
		}
	}
	[branch] if ( fk > 0.0 && f >= 0.0 && f < WD_FLICKER_LIFE )
	{
		float burst	= fk * exp( -f / 0.08 );
		dip		*= 1.0 - 0.12 * burst;
		gain		+= 1.5 * burst;
		glow		+= 0.06 * burst * float3( 0.75, 0.85, 1.0 );
	}
}

// The screen edge that faces a view space direction, the centre without a side or facing the glass head on
float2 get_view_origin ( float3 d )
{
	float3 across	= normalize( mul( m_WV, float4( 1.0, 0.0, 0.0, 0.0 ) ).xyz );
	float3 up	= normalize( mul( m_WV, float4( 0.0, 1.0, 0.0, 0.0 ) ).xyz );
	float2 side	= float2( dot( d, across ), dot( d, up ) );
	float2 n	= side / WD_PANEL_SIZE;
	float edge	= max( max( abs( n.x ), abs( n.y ) ), 1e-5 );
	return 0.5 + 0.6 * (n / edge) * smoothstep( 0.1, 0.6, length( side ) );
}

float2 get_strike_origin ( float4 dir )
{
	return get_view_origin( mul( m_V, float4( dir.xyz, 0.0 ) ) );
}

// A rainbow degauss blotch from the struck edge that rings down at 7 Hz, and a rolling hum bar
float3 apply_degauss ( float3 rgb, float s, float k, float2 norm, float4 dir )
{
	float a		= s - (0.03 + 0.07 * k);
	[branch] if ( k > 0.0 && a >= 0.0 && s < WD_STRIKE_LIFE )
	{
		float2 du	= (norm - get_strike_origin( dir )) * float2( WD_PANEL_SIZE.x / WD_PANEL_SIZE.y, 1.0 );
		float d		= length( du );
		float coil	= exp( -a / (0.35 + 0.35 * k) );
		float wob	= sin( a * WD_SWIRL_WOBBLE ) * coil;
		float blot	= exp( -pow( d / (0.35 + 0.6 * k + 0.4 * a), 2.0 ) ) * coil;
		float3 tint	= wd_hue( atan2( du.y, du.x ) / 6.2831853 + d * 2.2 + 0.18 * wob ) * 1.7;
		rgb		= lerp( rgb, rgb * tint, saturate( 0.65 * k * blot * (0.75 + 0.25 * wob) ) );
		float phase	= frac( norm.y - a * 5.0 ) - 0.5;
		rgb		*= 1.0 - 0.35 * k * coil * exp( -phase * phase * 40.0 );
	}
	return rgb;
}

// Strikes magnetise the shadow mask, purity stains spread around where they landed until a degauss rings them out
float3 apply_magnetism ( float3 rgb, float2 norm, float4 mag, float start )
{
	float s		= timers.x - start;
	float ringing	= s >= 0.0 && s < WD_DEGAUSS_LIFE ? 1.0 : 0.0;
	float settle	= lerp( 1.0, exp( -s / 0.6 ), ringing );
	float burst	= ringing * exp( -s / 0.4 );
	float wob	= ringing * sin( s * WD_SWIRL_WOBBLE ) * exp( -s / 0.6 );
	float2 du	= (norm - get_view_origin( mag.xyz )) * float2( WD_PANEL_SIZE.x / WD_PANEL_SIZE.y, 1.0 );
	float d		= length( du );
	float purity	= sin( norm.x * 5.1 + norm.y * 2.3 ) * sin( norm.y * 4.7 - norm.x * 1.9 );
	float blot	= exp( -pow( d / 0.55, 2.0 ) );
	float3 tint	= wd_hue( atan2( du.y, du.x ) / 6.2831853 + d * 1.6 + 0.25 * purity + 0.35 * wob ) * 1.7;
	float weight	= saturate( mag.w * (0.55 * blot + 0.1 + 0.1 * purity + 0.6 * burst) ) * settle;
	return lerp( rgb, rgb * tint, weight );
}

// A wave hit browns the device out like a tube losing its supply, a short surge, the scan collapsing to a dot that fades,
// one failed restart, then the deflection ringing back out over stale memory in blocks the redraw wipes from the top
float3 apply_brownout ( float3 rgb, float s, float k, float seed, float2 norm, float2 grid )
{
	float dark_end	= get_brownout_dark( k );
	float boot_end	= dark_end + WD_BROWNOUT_BOOT;
	uint key	= wd_hash( asuint( seed ) );
	uint2 cell	= (uint2)( floor( grid ) + 8192.0 );
	float2 raster	= get_brownout_raster( s, k );
	// the beam's energy packs into a smaller raster, up to what the phosphor can show
	float gain	= min( WD_BROWNOUT_PEAK, rsqrt( max( raster.x * raster.y, 1e-4 ) ) );
	float3 o;
	if ( s < WD_BROWNOUT_FLASH )
	{
		o		= rgb * 1.8 + 0.08 * wd_rand( cell.x ^ wd_hash( cell.y ^ key ) );
	}
	else if ( s < dark_end )
	{
		float u		= s - WD_BROWNOUT_FLASH;
		float glow	= u < 2.0 * WD_BROWNOUT_FOLD ? 1.0 : exp( -(u - 2.0 * WD_BROWNOUT_FOLD) / WD_BROWNOUT_GLOW );
		glow		= is_brownout_retry( s, k ) ? 0.5 : glow;
		o		= (rgb + 0.4 * (1.0 - raster.y)) * gain * glow;
	}
	else
	{
		float2 tile	= floor( norm * float2( 12.0, 9.0 ) );
		uint t		= wd_hash( (uint)( tile.x + 32.0 * tile.y ) ^ key );
		float3 ink	= float3( t & 1u, (t >> 1u) & 1u, (t >> 2u) & 1u ) * ((t & 8u) ? 0.8 : 0.4);
		uint kind	= (t >> 4u) & 3u;
		float bits	= wd_rand( cell.x ^ wd_hash( cell.y ^ t ) );
		float3 junk	= kind == 0u ? ink : kind == 1u ? ink * (float)( (cell.x >> 1u) & 1u ) : kind == 2u ? ink * step( 0.5, bits ) : float3( 0.0, 0.0, 0.0 );
		o		= (norm.y < (s - boot_end) / WD_BROWNOUT_REDRAW ? rgb : junk) * gain;
	}
	// each row's ends tear in and out while the sync is lost
	uint row	= wd_hash( (uint)( norm.y * 48.0 ) ^ wd_hash( (uint)( timers.x * 60.0 ) ^ key ) );
	float tear	= WD_BROWNOUT_TEAR * get_brownout_unrest( s, k );
	float left	= tear * (row & 65535u) / 65535.0;
	float right	= tear * (row >> 16u) / 65535.0;
	return norm.x < left || norm.x > 1.0 - right ? 0.0 : o;
}

// Colour snow, diagonal sync loss bars, a fast hum bar, torn rows and a brownout flicker, with the strike dip on top
float3 apply_emission ( float3 rgb, float level, float dip, float gain, float3 glow, float2 norm, float2 grid, bool roll )
{
	uint2 cell	= (uint2)( floor( grid ) + 8192.0 );
	uint row	= wd_hash( cell.y ^ wd_hash( (uint)( timers.x * 30.0 ) ) );
	if ( roll )
	{
		float phase	= frac( norm.y - timers.x * 0.9 ) - 0.5;
		float bar	= exp( -phase * phase * 60.0 );
		float tear	= (row >> 16u) / 65535.0 > 1.0 - 0.08 * level ? 0.35 : 1.0;
		float sync	= smoothstep( 0.18, 0.0, frac( norm.x * 0.8 + norm.y * 6.0 - timers.x * 3.1 ) );
		rgb		*= saturate( 1.0 - 0.45 * level * bar ) * lerp( 1.0, tear, saturate( level ) ) * saturate( 1.0 - 0.6 * level * sync );
	}
	rgb		*= (1.0 - 0.25 * level * (0.5 + 0.5 * sin( timers.x * 7.3 ))) * dip;
	float3 snow	= float3( wd_rand( cell.x ^ row ), wd_rand( cell.x ^ row ^ 0x68e3u ), wd_rand( cell.x ^ row ^ 0xb529u ) ) - 0.5;
	rgb		+= snow * 0.45 * (level + 0.8 * (gain - 1.0)) + glow;
	return max( 0.0, rgb );
}

// Two beats a heartbeat, the second weaker
float get_psy_pulse ()
{
	float beat	= frac( timers.x / bus_wd_screen_tuning.x );
	return exp( -pow( (beat - 0.05) * 30.0, 2.0 ) ) + 0.6 * exp( -pow( (beat - 0.2) * 30.0, 2.0 ) );
}

// Double vision offset in panel fractions, drifting slowly and kicked wider on each heartbeat
float2 get_psy_ghost_shift ( float drop )
{
	float reach	= (0.012 + 0.02 * get_psy_pulse()) * smoothstep( 0.1, 0.8, drop ) * bus_wd_screen_tuning.w;
	return reach * float2( sin( timers.x * 0.7 ), 0.6 * sin( timers.x * 0.53 + 1.3 ) );
}

// A heartbeat dim, colour draining out and fine grain, drop is the psy health lost
float3 apply_psy ( float3 rgb, float drop, float2 grid )
{
	float level	= bus_wd_screen_tuning.y * drop;
	rgb		*= 1.0 - 0.35 * level * get_psy_pulse();
	float grey	= dot( rgb, float3( 0.299, 0.587, 0.114 ) );
	rgb		= lerp( rgb, grey, 1.2 * level );
	uint2 cell	= (uint2)( floor( grid ) + 8192.0 );
	float grain	= wd_rand( cell.x ^ wd_hash( cell.y ^ wd_hash( (uint)( timers.x * 30.0 ) ) ) ) - 0.5;
	return max( 0.0, rgb + grain * 0.12 * level );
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
	float4 fx	= bus_wd_screen_interference;
#ifdef WD_NAV_JAM
	[branch] if ( fx.y > 0.0 )
		rgb		= apply_jam( rgb, fx.y, norm, grid, roll );
#endif
	float4 hit	= bus_wd_screen_strike;
	float dip, gain;
	float3 glow;
	get_strike_dip( timers.x - hit.x, hit.y, timers.x - hit.z, hit.w, dip, gain, glow );
	[branch] if ( fx.x > 0.0 || gain > 1.0 )
		rgb		= apply_emission( rgb, fx.x, dip, gain, glow, norm, grid, roll );
	[branch] if ( roll )
	{
		rgb		= apply_degauss( rgb, timers.x - hit.x, hit.y, norm, bus_wd_screen_strike_dir );
		[branch] if ( bus_wd_screen_strike_mag.w > 0.0 )
			rgb	= apply_magnetism( rgb, norm, bus_wd_screen_strike_mag, bus_wd_screen_strike_dir.w );
	}
	[branch] if ( fx.z > 0.0 )
		rgb		= apply_psy( rgb, fx.z, grid );
	float4 down	= bus_wd_screen_brownout;
	float since	= timers.x - down.x;
	[branch] if ( down.y > 0.0 && since >= 0.0 && since < get_brownout_end( down.y ) )
		rgb		= apply_brownout( rgb, since, down.y, down.x, norm, grid );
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
