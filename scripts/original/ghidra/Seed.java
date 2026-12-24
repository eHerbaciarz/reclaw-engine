import ghidra.app.script.GhidraScript;
import ghidra.program.model.address.*;
import ghidra.program.model.listing.*;
import ghidra.program.model.mem.*;
import ghidra.program.model.symbol.*;
import java.nio.file.*;
public class Seed extends GhidraScript {
  int made=0;
  void fn(Address a,String n) throws Exception {
    Function f=getFunctionAt(a);
    if (f==null) { Function in=getFunctionContaining(a); if (in!=null && n==null) return;
      if (getInstructionAt(a)==null) disassemble(a); f=createFunction(a,n); if (f!=null) made++; }
    if (f!=null && n!=null) try { f.setName(n,SourceType.USER_DEFINED); } catch (Exception e) { f.setName(n+"_"+a,SourceType.USER_DEFINED); }
  }
  public void run() throws Exception {
    for (String l: Files.readAllLines(Paths.get(getScriptArgs()[0]))) { String[] p=l.split(" "); if (p.length==2) fn(toAddr(Long.parseLong(p[0],16)),p[1]); }
    Memory m=currentProgram.getMemory(); long lo=0x401000,hi=0x50c000;
    // vtables and callback tables
    for (long a=0x50c000;a<0x533000;a+=4) { if (a>=0x520000-0 && a<0x520000) continue;
      long v; try { v=m.getInt(toAddr(a))&0xffffffffL; } catch (Exception e) { continue; }
      if (v>=lo&&v<hi&&(v&15)==0) { byte b=m.getByte(toAddr(v-1)); if (b==(byte)0x90||b==(byte)0xc3||b==(byte)0xcc||b==0) fn(toAddr(v),null); } }
    // code addresses pushed / stored as immediates (object logics, state handlers)
    for (long a=lo;a<hi-8;a++) { int op=m.getByte(toAddr(a))&255; long at=op==0x68?a+1:(op==0xc7&&(m.getByte(toAddr(a+1))&0xc0)==0?a+2:0); 
      if (at==0) continue; for (long q=at;q<=at+(op==0x68?0:4);q++) { long v=m.getInt(toAddr(q))&0xffffffffL;
        if (v>=lo&&v<hi&&(v&15)==0) { byte b=m.getByte(toAddr(v-1)); if (b==(byte)0x90||b==(byte)0xc3||b==(byte)0xcc) fn(toAddr(v),null); } } }
    println("SEEDED "+made);
  }
}
