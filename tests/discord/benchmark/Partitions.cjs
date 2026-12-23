'use strict';
const { Client, Events, Options, version } = require('discord.js');
const Assert = require('node:assert/strict');
const [Origin, CacheProfile] = process.argv.slice(2);
Assert.match(Origin, /^http:\/\/127\.0\.0\.1:\d+$/);
Assert.equal(version, '14.28.1');
const Count = Number(process.env.BENCH_COUNT);
const Warm = Number(process.env.BENCH_WARM);
const Shards = Number(process.env.BENCH_SHARDS);
const Guilds = ['288230376151711745', '288230376155906049', '288230376160100353', '288230376164294657'];
const Next = [1, 2, 3, 4];
const Times = new Float64Array(Count);
const Settings = { intents: 513, shards: 'auto', rest: { api: Origin + '/api' } };
if (CacheProfile === 'NoMessages') {
    Settings.makeCache = Options.cacheWithLimits({ ...Options.DefaultMakeCacheSettings, MessageManager: 0 });
}
const Bot = new Client(Settings);
Assert.equal(Bot.rest.options.api, Origin + '/api');
let Seen = 0;
let Invalid = 0;
let Connected = 0;
Bot.on(Events.Error, Value => { throw Value; });
Bot.once(Events.ClientReady, () => {
    Connected = Bot.ws.shards.size;
    Assert.equal(Bot.guilds.cache.size, 4);
    for (const [Index, Key] of Guilds.entries()) {
        Assert.equal(Bot.guilds.cache.get(Key).shardId, Index % Shards);
    }
});
Bot.on(Events.MessageCreate, Message => {
    const At = Number(process.hrtime.bigint()) / 1e6;
    if (Message.content === 'Finish') {
        Assert.equal(Connected, Shards);
        Assert.equal(Invalid, 0);
        Assert.equal(Seen, Warm + Count);
        Assert.equal(Message.channel.messages.cache.size,
            CacheProfile === 'NoMessages' ? 0 : Math.min(Seen / 4 + 1, 200));
        void Bot.destroy();
        for (let Index = 0; Index < Count; Index += 32) {
            const Chunk = Array.from(Times.subarray(Index, Index + 32), T => T.toFixed(6));
            console.log('[Bench:Received] ' + Chunk.join(' '));
        }
        console.log('[Bench:Done] ' + Seen + ' 0');
        return;
    }
    Seen++;
    const Id = Number(Message.id);
    const Index = (Id - 1) % 4;
    if (Id !== Next[Index] || Message.guildId !== Guilds[Index] || Message.content !== 'Payload' ||
        Message.author.bot || Message.author.id !== '9007199254740994') Invalid++;
    Next[Index] += 4;
    if (Id > Warm) Times[Id - Warm - 1] = At;
});
void Bot.login('local_test_only');
