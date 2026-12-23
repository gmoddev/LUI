--!strict
local Discord = require('@Discord/Discord')

assert(Discord.ShardForGuild('12582912', 4) == 3)
assert(Discord.ShardForGuild('18446744073709551615', 8) == 7)
print('[Discord:Library] Loaded ' .. Discord.Version)
