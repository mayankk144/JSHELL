The above program is an alternative to using standard system commands like cd, ls, pwd, etc as well as management of background process and handling/destruction of zombies processes.

The above program can be compiler using:
gcc jshell.c -o jshell

And run using:
./jshell

The commands are made in a custom manner by calling standard POSIX libraries and thus compatible with unix based OS (linux, mac os).