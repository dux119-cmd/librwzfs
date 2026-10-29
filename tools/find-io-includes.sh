grep -RInE --include='*.cpp' --include='*.c' --include='*.h' '^[[:space:]]*#[[:space:]]*include[[:space:]]*[<"](filesystem|experimental/filesystem|stdio\.h|stdlib\.h|time\.h|cstdio|cstdlib|ctime|fcntl\.h|unistd\.h|dirent\.h|sys/(types|stat|statvfs|time|utime)\.h|utime\.h|io\.h|windows\.h|fileapi\.h|winbase\.h|aclapi\.h|shlobj\.h)[>"]' .

