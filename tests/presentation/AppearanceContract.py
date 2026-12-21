"""Executable design oracle for ADR 0096, NOT a production LUI resolver.

Runs declarative precedence cases without a native dependency. Stage 2 must replay
the same cases against the real resolver before claiming API conformance.
"""

import argparse
import copy
import json
from pathlib import Path


Colors = {"BackgroundColor3", "TextColor3", "BorderColor3"}
InheritedProperties = {"TextColor3", "TextSize", "FontFamily", "FontWeight"}


def Resolve(Context):
    Property = Context["Property"]
    Profile = Context["Profile"]
    if Profile not in ("Legacy", "Native", "Portable"):
        raise ValueError("InvalidProfile")
    if Context.get("HighContrast") and Property in Colors:
        if "SystemColor" not in Context:
            raise ValueError("MissingSystemColor")
        return {"Value": Context["SystemColor"], "Source": "Accessibility"}

    def Declaration(Value, Source):
        if Value["Kind"] == "Literal":
            return {"Value": Value["Value"], "Source": Source + ".Literal"}
        if Value["Kind"] != "Role":
            raise ValueError("InvalidDeclaration")
        Token = Value["Value"]
        if Token not in Context.get("Tokens", {}):
            raise ValueError("UnknownToken")
        return {"Value": Context["Tokens"][Token], "Source": Source + ".Role", "Token": Token}

    if "Local" in Context:
        return Declaration(Context["Local"], "Local")
    if Property in InheritedProperties:
        # Nearest authored ancestor first; native/theme defaults do not inherit.
        for Ancestor in Context.get("Ancestors", []):
            if Property in Ancestor:
                return Declaration(Ancestor[Property], "Inherited")
    if Profile != "Legacy":
        State = Context.get("State", {})
        Active = "Disabled" if not State.get("Enabled", True) else (
            "Pressed" if State.get("Pressed") else "Hover" if State.get("Hover") else "Base")
        Variant = Context.get("Variant", {})
        # Partial state rules fall back to variant base, then control theme.
        for Rules, Source in ((Variant.get(Active, {}), "Theme.Variant." + Active),
                              (Variant.get("Base", {}), "Theme.Variant.Base"),
                              (Context.get("ControlTheme", {}), "Theme.Control")):
            if Property in Rules:
                return Declaration(Rules[Property], Source)
        if Profile == "Native" and Context.get("PlatformAvailable"):
            # A delegation marker: the backend clears its LUI local value.
            return {"Value": None, "Source": "Platform", "Apply": "ClearLocalValue"}
    if Property not in Context.get("LegacyDefaults", {}):
        raise ValueError("MissingFallback")
    return {"Value": Context["LegacyDefaults"][Property], "Source": "LegacyDefault"}


def ResetStyle(Context):
    Result = copy.deepcopy(Context)
    Result.pop("Local", None)
    return Result


def RunCases(Cases):
    Seen = set()
    for Case in Cases:
        Id = Case["Id"]
        if Id in Seen:
            raise AssertionError("DuplicateCase:" + Id)
        Seen.add(Id)
        Original = copy.deepcopy(Case["Input"])
        Context = ResetStyle(Original) if Case.get("Operation") == "ResetStyle" else Original
        try:
            Result = Resolve(Context)
        except ValueError as Error:
            if Case.get("Error") != str(Error):
                raise AssertionError(Id + ": " + str(Error)) from Error
        else:
            if "Error" in Case or Result != Case["Expected"]:
                raise AssertionError(Id + ": " + json.dumps(Result))
        if Original != Case["Input"]:
            raise AssertionError(Id + ": input mutated")
    return len(Seen)


def Main():
    Parser = argparse.ArgumentParser(description=__doc__)
    Parser.add_argument("--cases", type=Path, default=Path(__file__).with_name("AppearanceCases.json"))
    Options = Parser.parse_args()
    Data = json.loads(Options.cases.read_text(encoding="utf-8"))
    assert Data["SchemaVersion"] == 1 and Data["Scope"] == "DesignOracleOnly"
    Count = RunCases(Data["Cases"])
    print(f"[LUI:AppearanceContract] {Count} design-oracle cases passed; run C++ runtime/native suites separately")


if __name__ == "__main__":
    Main()
