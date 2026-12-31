import Toolbox.PhysicalQualification

def main (args : List String) : IO Unit := do
  match args with
  | [revision, path] =>
      let payload ← IO.FS.readFile path
      Elpis.Toolbox.PhysicalQualification.run revision payload
  | _ =>
      throw (IO.userError "usage: toolbox_physical REVISION FILE")
