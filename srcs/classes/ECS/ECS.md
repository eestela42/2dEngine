


How to find the right entities for each system ?


Step 1 : storing the data

2 different data storages :
1) An array where the ID of an entity is the index of its data (for comon datas)
2) An array where the entity stores its index, but where do we store it ? (for rare datas)



Step 2 : Fetch the entities per system

Easy implementation : each sytem stores the IDs of the entities it needs

Better implementation : Have a tree of IDs made from the flags, each system fetch from this tree from the flags it needs
A system can either fetch one exact flag, or a flag + all its derived (the one under it, that have all its features + some more)

The tree 



Ok the the right implementation will be

for every system :
give the all the data arrays needed
create an array that holds all the entities ID that it will be applied too