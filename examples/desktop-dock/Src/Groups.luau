--!strict
export type Window = {
    Id: string,
    Title: string?,
    Application: string?,
    Class: string?,
    Active: boolean,
    Minimized: boolean,
    CanActivate: boolean,
    CanMinimize: boolean,
    CanRestore: boolean,
}

export type Group = {
    Id: string,
    Name: string,
    Parent: string,
    Temporary: boolean,
    Collapsed: boolean,
}

export type Model = {
    Groups: {Group},
    ById: {[string]: Group},
    Manual: {[string]: string},
    NextId: number,
    Automatic: boolean,
    Classifier: ((Window) -> string?)?,
}
export type SavedGroup = {Name: string, Parent: number, Collapsed: boolean}
export type Saved = {Version: number, Automatic: boolean, Groups: {SavedGroup}}

local Groups = {}
Groups.Inbox = ""

function Groups.New(): Model
    return {Groups = {}, ById = {}, Manual = {}, NextId = 0, Automatic = true}
end

function Groups.Add(Model: Model, Name: string, Parent: string, Temporary: boolean): Group?
    Name = string.match(Name, "^%s*(.-)%s*$") or ""
    if Name == "" or #Name > 48 or string.find(Name, "%c") or #Model.Groups >= 48
        or (Parent ~= Groups.Inbox and not Model.ById[Parent]) then return nil end
    Model.NextId += 1
    local Group: Group = {
        Id = "Group:" .. tostring(Model.NextId), Name = Name, Parent = Parent,
        Temporary = Temporary or (Parent ~= Groups.Inbox and Model.ById[Parent].Temporary),
        Collapsed = false,
    }
    Model.ById[Group.Id] = Group
    table.insert(Model.Groups, Group)
    return Group
end

function Groups.Remove(Model: Model, Id: string): string
    local Group = Model.ById[Id]
    if not Group then return Groups.Inbox end
    Model.ById[Id] = nil
    local Index = table.find(Model.Groups, Group)
    if Index then table.remove(Model.Groups, Index) end
    for _, Child in Model.Groups do
        if Child.Parent == Id then Child.Parent = Group.Parent end
    end
    for Window, Parent in Model.Manual do
        if Parent == Id then Model.Manual[Window] = Group.Parent end
    end
    return Group.Parent
end

function Groups.Assign(Model: Model, Window: string, Parent: string): boolean
    if Parent ~= Groups.Inbox and not Model.ById[Parent] then return false end
    Model.Manual[Window] = Parent
    return true
end

function Groups.Place(Model: Model, Window: Window): (string, string?)
    local Manual = Model.Manual[Window.Id]
    if Manual ~= nil then return Manual, nil end
    if Model.Classifier then
        local Ok, Match = pcall(Model.Classifier, table.clone(Window))
        if Ok and Match and (Match == Groups.Inbox or Model.ById[Match]) then return Match, nil end
    end
    local Application = Window.Application or Window.Class
    if Model.Automatic and Application and Application ~= "" then
        return "App:" .. string.lower(Application), Application
    end
    return Groups.Inbox, nil
end

function Groups.Save(Model: Model): Saved
    local Saved: Saved = {Version = 1, Automatic = Model.Automatic, Groups = {}}
    local Indices: {[string]: number} = {}
    for _, Group in Model.Groups do
        if not Group.Temporary then
            table.insert(Saved.Groups, {
                Name = Group.Name, Parent = Indices[Group.Parent] or 0, Collapsed = Group.Collapsed,
            })
            Indices[Group.Id] = #Saved.Groups
        end
    end
    return Saved
end

function Groups.Load(Data: any): Model?
    if type(Data) ~= "table" or Data.Version ~= 1 or type(Data.Automatic) ~= "boolean"
        or type(Data.Groups) ~= "table" or #Data.Groups > 48 then return nil end
    local Model = Groups.New()
    Model.Automatic = Data.Automatic
    for Index, Saved in Data.Groups do
        if type(Index) ~= "number" or Index ~= #Model.Groups + 1 or type(Saved) ~= "table"
            or type(Saved.Name) ~= "string" or type(Saved.Parent) ~= "number" or Saved.Parent % 1 ~= 0
            or Saved.Parent < 0 or Saved.Parent >= Index or type(Saved.Collapsed) ~= "boolean" then return nil end
        local Parent = if Saved.Parent == 0 then Groups.Inbox else Model.Groups[Saved.Parent].Id
        local Group = Groups.Add(Model, Saved.Name, Parent, false)
        if not Group then return nil end
        Group.Collapsed = Saved.Collapsed
    end
    return Model
end

return Groups
