import ghidra.app.script.GhidraScript;
import ghidra.app.decompiler.*;
import ghidra.program.model.listing.*;
import ghidra.program.model.symbol.*;
import java.io.*;
import java.util.*;
public class DumpAll extends GhidraScript {
  public void run() throws Exception {
    String out=getScriptArgs()[0];
    DecompInterface d=new DecompInterface(); d.openProgram(currentProgram);
    PrintWriter c=new PrintWriter(out+"/all.c"), idx=new PrintWriter(out+"/functions.tsv");
    int ok=0,bad=0;
    for (Function f: currentProgram.getFunctionManager().getFunctions(true)) {
      if (monitor.isCancelled()) break;
      DecompileResults r=d.decompileFunction(f,60,monitor);
      String a=f.getEntryPoint().toString();
      StringBuilder sb=new StringBuilder();
      for (Function g: f.getCalledFunctions(monitor)) sb.append(g.getEntryPoint()).append(',');
      idx.println(a+"\t"+f.getName(true)+"\t"+f.getBody().getNumAddresses()+"\t"+f.getCallingFunctions(monitor).size()+"\t"+sb);
      if (r.decompileCompleted()) { ok++; c.println("//@@ "+a+" "+f.getName(true)); c.println(r.getDecompiledFunction().getC()); }
      else { bad++; c.println("//@@ "+a+" FAILED "+r.getErrorMessage()); }
    }
    c.close(); idx.close(); println("DECOMP ok="+ok+" bad="+bad);
  }
}
