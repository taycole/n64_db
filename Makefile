game_db: game_db.c
	gcc -std=gnu99 -Wall -Werror game_db.c sqlite3.c -o game_db
