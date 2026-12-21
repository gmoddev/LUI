--!strict
local Service = {}
function Service.Ready(): boolean return app:GetService("ServiceHost"):Ready() end
function Service.Stop(): boolean return app:GetService("ServiceHost"):Stop() end
function Service.GetState(): string return app:GetService("ServiceHost"):GetState() end
function Service.OnStopping(Callback: (string) -> ())
    return app:GetService("ServiceHost").Stopping:Connect(Callback)
end
return table.freeze(Service)
