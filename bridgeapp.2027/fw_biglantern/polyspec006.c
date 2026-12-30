#include "ch32fun.h"
#include <stdio.h>


#define TIMESLOTS 1024
#define LEDS 12

uint8_t cmask[TIMESLOTS];
uint8_t dmask[TIMESLOTS];

int inputoverride;

// To reorder from IR red to end UVs
const int ledOrder[LEDS] = { 5, 7, 9, 10, 4, 6, 11, 2, 1, 0, 3, 8 };

// 0  423         : Royal Blue 440
// 1  447         : Lake Blue 455
// 2  425         : Cyan 490
// 3  410         : UV395
// 4  430         : 570-580 Yellow-Green
// 5  70          : IR930 @3W (note: should probably increase to 5W) ?? Is there a protection?
// 6  410         : 550-560 Green
// 7  387         : Deep Red 660
// 8  435         : UV365
// 9  344         : Red 625
// 10 380         : Amber 595
// 11 440         : Green 525

uint16_t maxConducts[LEDS] = {
	423,
	447,
	425,
	410,
	430,
	70,
	410,
	387,
	435,
	344,
	380,
	440,
};
uint16_t curConductTimes[LEDS];

void UpdateDMAMap()
{
	static uint8_t remask[12] = {
		0x01, 0x02, 0x04, 0x08, 0x10, 0x20, 0x40, 0x80,
		0x01, 0x04, 0x08, 0x80 };
	int i;
	for( i = 0; i < LEDS; i++ )
	{
		int ct = curConductTimes[i];
		int rv = 0;

		uint8_t * ptr = (i < 8)?cmask:dmask;
		unsigned mask = remask[i];
		unsigned maskinv = ~mask;

		// Go backwards so we never accidentally race, and reduces chance of on-times collding.
		for( int t = TIMESLOTS-1; t >= 0; t-- )
		{
			if( rv >= TIMESLOTS-1 )
			{
				*(ptr++) |= mask;
				rv -= TIMESLOTS;
			}
			else
			{
				*(ptr++) &= maskinv;
			}
			rv += ct;
		}
	}
}

void SetIntensity( int led, int conducttime )
{
	curConductTimes[led] = conducttime;
}

int GammaRamp( int led, int ramp )
{
	// Where return is
	//          0 for ramp < 0
	//  log for 1 to 65535
	//  solid for 65536 to 131071
	//  log for 131072 to 196607
	///         0 for 196608+

	uint32_t rv;
#if 0
	if( ramp < 0 || ramp >= 196608 ) return 0;
	if( ramp < 65536 )
		rv = ramp;
	else if( ramp < 131072 )
		rv = 65535;
	else
		rv = 196607 - ramp;
#else
	if( ramp < 0 || ramp >= 262144 ) return 0;
	if( ramp < 131072 )
		rv = ramp>>1;
	else
		rv = (262143-ramp)>>1;
#endif

	// rv = 0 to 65535 (inclusive)
	// Square power.
	//uint32_t rvsq = rv * rv;

	uint32_t power = (maxConducts[led] * (uint64_t)rv)>>16;

	return power;
}

// Receiving bytes from host.  Override if you wish.
void handle_debug_input( int numbytes, uint8_t * data )
{
	// Look for `channel | 0x30` `value`
	while( numbytes-- )
	{
		int c = *(data++);

		static int mode = 0;
		static int channel = 0;
		if( mode == 0 )
		{
			if( c >= 0x30 && c < 0x30 + LEDS )
			{
				channel = c - 0x30;
				mode = 1;
			}
		}
		else if( mode == 1)
		{
			if( inputoverride == 0 )
			{
				for( int i = 0; i < 12; i++ )
					SetIntensity( i, 0 );
			}

			uint32_t power = (maxConducts[ledOrder[channel]] * (uint64_t)c)>>8;
			SetIntensity( ledOrder[channel], power );

			if( channel == LEDS-1 )
			{
				UpdateDMAMap();
				inputoverride = 1;
			}
			mode = 0;
		}
	}
}

int main()
{
	SystemInit();
	printf( "Starting BigLanter Firmware\n" );
	Delay_Ms( 1800 );
	// Enable GPIOs + timer1
	RCC->APB2PCENR = RCC_APB2Periph_GPIOD | RCC_APB2Periph_GPIOC | RCC_APB2Periph_TIM1 | RCC_APB2Periph_GPIOA;

	GPIOC->CFGLR = 0x11111111;
	GPIOD->CFGLR = 0x14441141; // PD0,2,3,7 outputs 
	RCC->AHBPCENR = RCC_AHBPeriph_SRAM | RCC_AHBPeriph_DMA1;

	// 2.2MHz is typically stable for one channel.  We will target 2 channels, each at 1MHz. TODO: Revisit.

	// DMA1CH2 corresponds to T1C1
	DMA1_Channel2->CNTR = sizeof(cmask) / sizeof(cmask[0]);
	DMA1_Channel2->MADDR = (uint32_t)cmask;
	DMA1_Channel2->PADDR = (uint32_t)&GPIOC->OUTDR; // This is the output register for out buffer.
	DMA1_Channel2->CFGR =
		DMA_CFGR1_DIR |                      // MEM2PERIPHERAL
		DMA_CFGR1_PL |                       // High priority.
		0 |                                  // 8-bit memory
		0 |                                  // 8-bit peripheral
		DMA_CFGR1_MINC |                     // Increase memory.
		DMA_CFGR1_CIRC |                     // Circular mode.
		0 |                                  // Half-trigger
		0 |                                  // Whole-trigger
		DMA_CFGR1_EN;                        // Enable
	DMA1_Channel2->CFGR |= DMA_CFGR1_EN;

	// DMA1CH3 corresponds to T1C2
	DMA1_Channel3->CNTR = sizeof(dmask) / sizeof(dmask[0]);
	DMA1_Channel3->MADDR = (uint32_t)dmask;
	DMA1_Channel3->PADDR = (uint32_t)&GPIOD->OUTDR; // This is the output register for out buffer.
	DMA1_Channel3->CFGR =
		DMA_CFGR1_DIR |                      // MEM2PERIPHERAL
		DMA_CFGR1_PL |                       // High priority.
		0 |                                  // 8-bit memory
		0 |                                  // 8-bit peripheral
		DMA_CFGR1_MINC |                     // Increase memory.
		DMA_CFGR1_CIRC |                     // Circular mode.
		0 |                                  // Half-trigger
		0 |                                  // Whole-trigger
		DMA_CFGR1_EN;                        // Enable
	DMA1_Channel3->CFGR |= DMA_CFGR1_EN;


	// NOTE: You can also hook up DMA1 Channel 3 to T1C2,
	// if you want to output to multiple IO ports at
	// at the same time.  Just be aware you have to offset
	// the time they read at by at least 1/8Mth of a second.

	// Setup Timer1.
	RCC->APB2PRSTR = RCC_APB2Periph_TIM1;    // Reset Timer
	RCC->APB2PRSTR = 0;

	// Timer 1 setup.
	TIM1->PSC = 0x0000;                      // Prescaler
	TIM1->ATRLR = 23;                        // Auto Reload - sets period (48MHz/this)
	TIM1->SWEVGR = TIM1_SWEVGR_UG | TIM1_SWEVGR_TG;          // Reload immediately + Trigger DMA
	TIM1->CCER = TIM1_CCER_CC1E | TIM1_CCER_CC1P | TIM1_CCER_CC2E | TIM1_CCER_CC2P;        // Enable CH1+2 output, positive pol
	TIM1->CHCTLR1 = TIM1_CHCTLR1_OC1M_2 | TIM1_CHCTLR1_OC1M_1 | TIM1_CHCTLR1_OC2M_2 | TIM1_CHCTLR1_OC2M_1; // CH1+2 Mode is output, PWM1 (CC1S = 00, OC1M = 110)
	TIM1->CH1CVR = 1;                        // Set the Capture Compare Register value to 50% initially
	TIM1->CH2CVR = 13;                        // Set the Capture Compare Register value to 50% initially
	TIM1->BDTR = TIM1_BDTR_MOE;                    // Enable TIM1 outputs
	TIM1->CTLR1 = TIM1_CTLR1_CEN;                   // Enable TIM1
	TIM1->DMAINTENR = TIM1_DMAINTENR_UDE | TIM1_DMAINTENR_CC1DE | TIM1_DMAINTENR_CC2DE;   // Trigger DMA on TC match 1 (DMA Ch2) and TC match 2 (DMA Ch3)

	uint32_t UpdateTimeAt = SysTick->CNT + Ticks_from_Ms( 10 );
	int phase = 0;

	// Wild purple.
	//SetIntensity( 0, 200 ); 	SetIntensity( 5, 200 ); 	UpdateDMAMap();
	//while(1);

	while(1)
	{

		if( TimeElapsed32( SysTick->CNT, UpdateTimeAt ) >= 0 )
		{
			phase++;

			if(0)
			{
				for( int i = 0; i < LEDS; i++ )
					SetIntensity( i, 0 );

				int ledno = ledOrder[phase % LEDS];

				SetIntensity( ledno, maxConducts[ledno] );
				UpdateDMAMap();
				UpdateTimeAt += Ticks_from_Ms( 1000 );
			}
			else if( !inputoverride )
			{
				for( int led = 0; led < LEDS; led++ )
				{
					unsigned led_disp = 80000;
					unsigned rv = (phase * 300)+led*led_disp;
					rv = rv % (led_disp*LEDS);
					int p = GammaRamp( ledOrder[led], rv ); 
					SetIntensity( ledOrder[led], p );
				}
				UpdateDMAMap();
				UpdateTimeAt += Ticks_from_Ms( 10 );
			}
			else
			{
				UpdateTimeAt += Ticks_from_Ms( 1000 );
			}
		}

		poll_input();
	}
}

