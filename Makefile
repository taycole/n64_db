game_db: game_db.c
	gcc -std=gnu99 -Wall -Werror -g game_db.c -lsqlite3 -o game_db
