--!strict
-- Discord transports permission sets as decimal strings. Two 32-bit limbs
-- keep individual high bits and low bits intact through every conversion.
export type Overwrite = {Id: string, Type: 'Role' | 'Member', Allow: string?, Deny: string?}
export type Input = {
    GuildId: string, OwnerId: string, UserId: string, RoleIds: {string},
    Roles: {{Id: string, Permissions: string}}, Overwrites: {Overwrite}?, TimedOut: boolean?,
}

local Flags: {[string]: number} = {
    CreateInstantInvite = 0, KickMembers = 1, BanMembers = 2, Administrator = 3,
    ManageChannels = 4, ManageGuild = 5, AddReactions = 6, ViewAuditLog = 7,
    PrioritySpeaker = 8, Stream = 9, ViewChannel = 10, SendMessages = 11,
    SendTTSMessages = 12, ManageMessages = 13, EmbedLinks = 14, AttachFiles = 15,
    ReadMessageHistory = 16, MentionEveryone = 17, UseExternalEmojis = 18, ViewGuildInsights = 19,
    Connect = 20, Speak = 21, MuteMembers = 22, DeafenMembers = 23, MoveMembers = 24, UseVAD = 25,
    ChangeNickname = 26, ManageNicknames = 27, ManageRoles = 28, ManageWebhooks = 29,
    ManageGuildExpressions = 30, UseApplicationCommands = 31, RequestToSpeak = 32, ManageEvents = 33,
    ManageThreads = 34, CreatePublicThreads = 35, CreatePrivateThreads = 36, UseExternalStickers = 37,
    SendMessagesInThreads = 38, UseEmbeddedActivities = 39, ModerateMembers = 40,
    ViewCreatorMonetizationAnalytics = 41, UseSoundboard = 42, CreateGuildExpressions = 43,
    CreateEvents = 44, UseExternalSounds = 45, SendVoiceMessages = 46, SetVoiceChannelStatus = 48,
    SendPolls = 49, UseExternalApps = 50, PinMessages = 51, BypassSlowmode = 52,
}
table.freeze(Flags)
local Base = 4294967296
local function Parse(Value: string): (number, number)
    assert(type(Value) == 'string' and #Value <= 20 and string.match(Value, '^%d+$'), '[Discord:Permissions] InvalidMask')
    local Low: number, High: number = 0, 0
    for Index = 1, #Value do
        Low = Low * 10 + string.byte(Value, Index) - 48
        High = High * 10 + math.floor(Low / Base)
        Low %= Base
    end
    assert(High < Base, '[Discord:Permissions] MaskOverflow')
    return Low, High
end

local function Decimal(Low: number, High: number): string
    if High == 0 then return tostring(Low) end
    local Value = ''
    repeat
        local Carry = High % 10 * Base + Low
        High, Low = math.floor(High / 10), math.floor(Carry / 10)
        Value = string.char(48 + Carry % 10) .. Value
    until High == 0 and Low == 0
    return Value
end

local function Bit(Name: string): (number, number)
    local Index = assert(Flags[Name], '[Discord:Permissions] UnknownFlag')
    if Index < 32 then return bit32.lshift(1, Index), 0 end
    return 0, bit32.lshift(1, Index - 32)
end

local function Bits(Names: {string}): string
    local Low: number, High: number = 0, 0
    for _, Name in Names do
        local A, B = Bit(Name)
        Low = bit32.bor(Low, A)
        High = bit32.bor(High, B)
    end
    return Decimal(Low, High)
end

local function Has(Value: string, Name: string, CheckAdmin: boolean?): boolean
    local Low, High = Parse(Value)
    local A, B = Bit(Name)
    return (CheckAdmin ~= false and bit32.btest(Low, 8)) or bit32.btest(Low, A) or bit32.btest(High, B)
end

-- Has inspects the actual permission bits. Can also accounts for documented
-- implicit denials at the point of use. A thread uses its parent's mask.
local RequiresMessage: {[string]: boolean} = {
    SendTTSMessages = true, MentionEveryone = true, EmbedLinks = true, AttachFiles = true,
    SendVoiceMessages = true, SendPolls = true,
}
local RequiresConnection: {[string]: boolean} = {
    Speak = true, Stream = true, PrioritySpeaker = true, UseVAD = true, RequestToSpeak = true,
    ManageChannels = true, ManageRoles = true, UseSoundboard = true, UseExternalSounds = true,
}
local GuildOnly: {[string]: boolean} = {
    KickMembers = true, BanMembers = true, Administrator = true, ManageGuild = true,
    ViewAuditLog = true, ViewGuildInsights = true, ChangeNickname = true, ManageNicknames = true,
    ManageGuildExpressions = true, ModerateMembers = true, ViewCreatorMonetizationAnalytics = true,
    CreateGuildExpressions = true,
}
table.freeze(RequiresMessage)
table.freeze(RequiresConnection)
table.freeze(GuildOnly)

local function IsThread(ChannelType: number?): boolean
    return ChannelType == 10 or ChannelType == 11 or ChannelType == 12
end

local function Can(Value: string, Name: string, ChannelType: number?, Connected: boolean?): boolean
    if ChannelType == nil or GuildOnly[Name] then return Has(Value, Name) end
    local Low, High = Parse(Value)
    local Send = if IsThread(ChannelType) then 'SendMessagesInThreads' else 'SendMessages'
    local A, B = Bit(if Name == 'SendMessages' then Send else Name)
    if bit32.btest(Low, 8) then return true end
    if not bit32.btest(Low, 1024) or not (bit32.btest(Low, A) or bit32.btest(High, B)) then return false end
    if RequiresMessage[Name] then
        local C, D = Bit(Send)
        return bit32.btest(Low, C) or bit32.btest(High, D)
    end
    if (ChannelType == 2 or ChannelType == 13) and not bit32.btest(Low, 1048576) then
        if Name == 'SetVoiceChannelStatus' then return Connected == true end
        if RequiresConnection[Name] then return false end
    end
    return true
end

local AllLow: number, AllHigh: number = 0, 0
for Name in Flags do
    local A, B = Bit(Name)
    AllLow = bit32.bor(AllLow, A)
    AllHigh = bit32.bor(AllHigh, B)
end

local function Validate(Value: string): string
    local Low, High = Parse(Value)
    return Decimal(Low, High)
end

local function Resolve(Context: Input): string
    if Context.OwnerId == Context.UserId then return Decimal(AllLow, AllHigh) end
    local Assigned: {[string]: boolean} = {[Context.GuildId] = true}
    for _, Id in Context.RoleIds do Assigned[Id] = true end
    local Low: number, High: number = 0, 0
    local Found: {[string]: boolean} = {}
    for _, Role in Context.Roles do
        if Assigned[Role.Id] then
            local A, B = Parse(Role.Permissions)
            Low = bit32.bor(Low, A)
            High = bit32.bor(High, B)
            Found[Role.Id] = true
        end
    end
    for Id in Assigned do assert(Found[Id], '[Discord:Permissions] IncompleteRoles') end
    if bit32.btest(Low, 8) then return Decimal(bit32.bor(Low, AllLow), bit32.bor(High, AllHigh)) end

    -- @everyone first, then the union of matching roles, then this member.
    -- At each level all allows take precedence over all denies.
    if Context.Overwrites then
        for Layer = 1, 3 do
            local Permit: number, PermitHigh: number, Deny: number, DenyHigh: number = 0, 0, 0, 0
            for _, Entry in Context.Overwrites do
                local Group = if Entry.Type == 'Member' then (if Entry.Id == Context.UserId then 3 else 0)
                    elseif Entry.Id == Context.GuildId then 1 elseif Assigned[Entry.Id] then 2 else 0
                if Group == Layer then
                    local A, B = Parse(Entry.Allow or '0')
                    local C, D = Parse(Entry.Deny or '0')
                    Permit = bit32.bor(Permit, A)
                    PermitHigh = bit32.bor(PermitHigh, B)
                    Deny = bit32.bor(Deny, C)
                    DenyHigh = bit32.bor(DenyHigh, D)
                end
            end
            Low = bit32.bor(bit32.band(Low, bit32.bnot(Deny)), Permit)
            High = bit32.bor(bit32.band(High, bit32.bnot(DenyHigh)), PermitHigh)
        end
    end
    if Context.TimedOut then return Decimal(bit32.band(Low, 1024 + 65536), 0) end
    return Decimal(Low, High)
end

return table.freeze({Bits = Bits, Has = Has, Can = Can, IsThread = IsThread, Resolve = Resolve, Validate = Validate})
