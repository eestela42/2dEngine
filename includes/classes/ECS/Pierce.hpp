#ifndef PIERCE_HPP
#define PIERCE_HPP

/*
How many enemies a bullet goes through. It is random, and set with 3 numbers:

	{5, 7, 50}		50% of the bullets go through 5 to 7 enemies
					(the others: half of them less than 5, half of them more than 7)
	{0, 0, 100}		stops in the first one, always

At each enemy the bullet has a chance to go through, smaller than at the one before: it always stops in the end.
pierce_odds finds these chances from the 3 numbers.
*/
typedef struct s_pierce
{
	float	from;
	float	to;
	float	percent;
}	t_pierce;

typedef struct s_pierce_odds
{
	float	size;			// enemies: about a third of the bullets go through more than this
	float	power;			// more than 1: the chance gets smaller at each enemy
	int		sure;			// always goes through these first ones
	int		last;			// never goes through more than this
}	t_pierce_odds;

t_pierce_odds	pierce_odds(const t_pierce *pierce);
/* The chance to go through this enemy, 0..1. hit: 1 for the first one */
float			pierce_chance(const t_pierce_odds *odds, int hit);

#endif
