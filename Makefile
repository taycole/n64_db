game_db: game_db.c
	gcc game_db.c -std=gnu99 -Wall -Werror -lsqlite3 -o game_db
