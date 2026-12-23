--!strict
-- Read one 20 ms frame at a time. The original buffer remains caller-owned.
local Discord = require('@Discord/Discord')

local function Wav(Data: buffer): Discord.AudioSource
    local Size = buffer.len(Data)
    local Invalid = '[Discord:Voice] InvalidWav'
    assert(Size >= 12 and buffer.readstring(Data, 0, 4) == 'RIFF'
        and buffer.readstring(Data, 8, 4) == 'WAVE' and buffer.readu32(Data, 4) == Size - 8, Invalid)
    local At, Block, First, Last = 12, 0, 0, 0
    while At < Size do
        assert(At + 8 <= Size, Invalid)
        local Kind = buffer.readstring(Data, At, 4)
        local Bytes = buffer.readu32(Data, At + 4)
        local Start = At + 8
        -- RIFF pads odd-sized chunks to the next word boundary. The pad is
        -- excluded from the recorded size of the chunk itself.
        At = Start + Bytes + Bytes % 2
        assert(At <= Size, Invalid)
        if Kind == 'fmt ' then
            assert(Block == 0 and Bytes >= 16, Invalid)
            local Channels = buffer.readu16(Data, Start + 2)
            assert(buffer.readu16(Data, Start) == 1 and (Channels == 1 or Channels == 2)
                and buffer.readu32(Data, Start + 4) == 48000 and buffer.readu16(Data, Start + 14) == 16,
                '[Discord:Voice] Expected48kPcm16')
            Block = Channels * 2
            assert(buffer.readu16(Data, Start + 12) == Block and buffer.readu32(Data, Start + 8) == 48000 * Block, Invalid)
        elseif Kind == 'data' then
            assert(Block > 0 and First == 0 and Bytes > 0 and Bytes % Block == 0, Invalid)
            First, Last = Start, Start + Bytes
        end
    end
    assert(First > 0, Invalid)
    local Offset = First
    local function Read(): buffer?
        if Offset >= Last then return nil end
        local Count = math.min(Last - Offset, 960 * Block)
        local Frame = buffer.create(3840)
        if Block == 4 then
            buffer.copy(Frame, 0, Data, Offset, Count)
        else
            for Index = 0, Count - 2, 2 do
                local Sample = buffer.readi16(Data, Offset + Index)
                buffer.writei16(Frame, Index * 2, Sample)
                buffer.writei16(Frame, Index * 2 + 2, Sample)
            end
        end
        Offset += Count
        return Frame
    end
    return {Format = 'PCM', Read = Read}
end

return table.freeze({Wav = Wav})
