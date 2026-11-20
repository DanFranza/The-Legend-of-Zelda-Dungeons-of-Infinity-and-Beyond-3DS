#ifndef FOOD_DATA_H
#define FOOD_DATA_H

/* FoodNames, FoodClasses and FoodHearts from the original __Food script. */
static const char *const FOOD_NAMES[FOOD_COUNT] = {
	"Cherries", "Blueberries", "Strawberry", "Kiwi", "Candy", "Lollypop", "Mushroom", "Apple",
	"Orange", "Pear", "Banana", "Carrot", "Potato", "Avocado", "Corn", "Watermelon",
	"Bananas", "Nuts", "Egg", "Cookie", "Milk", "Chocolate Milk", "Muffin", "Croissant",
	"Cheese", "Drumstick", "Pink Donut", "Chocolate Donut", "Popsicle", "Ice Cream Bar", "Energy Bar", "Lemon Tart",
	"Strawberry Cake Slice", "Chocolate Cake Slice", "Bacon & Eggs", "Sushi", "Fish", "Sandwich", "Broth", "Tomato Soup",
	"Salad", "Ramen", "Chili", "Pizza", "Hero Sandwich", "Burger", "Spaghetti", "Ham",
	"Strawberry Cake", "Chocolate Cake", "Chicken", "Golden Egg"
};
static const uint8_t FOOD_HEARTS[FOOD_COUNT] = {
	2, 2, 2, 2, 2, 2, 2, 3,
	3, 3, 3, 3, 3, 3, 4, 4,
	4, 3, 3, 3, 3, 4, 4, 4,
	4, 4, 4, 4, 4, 4, 5, 4,
	5, 5, 5, 5, 5, 5, 3, 4,
	4, 5, 5, 5, 6, 6, 6, 6,
	6, 6, 6, 16
};
static const uint8_t FOOD_GROUPS[5][15] = {
	{ 0, 1, 2, 3, 6, 4, 5 },
	{ 7, 8, 9, 10, 11, 12, 13, 17, 18, 19, 20, 38 },
	{ 16, 15, 14, 21, 22, 23, 24, 25, 26, 27, 28, 29, 31, 39, 40 },
	{ 30, 32, 33, 34, 35, 36, 37, 41, 42, 43 },
	{ 44, 45, 46, 47, 48, 49, 50 },
};
static const uint8_t FOOD_GROUP_SIZE[5] = { 7, 12, 15, 10, 7 };

#endif
