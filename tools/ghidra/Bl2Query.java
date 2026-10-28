// Read-only queries over the Borderlands2.exe Ghidra database.
// Args: <output file> <mode> [operands...]
//   imports                    every external symbol by library, with reference count and IAT slot
//   strings <regex>            defined strings matching regex, each with its referencing functions
//   callers <hexaddr>...       functions that reference each address
//   decompile <hexaddr>...     decompile the functions containing each address
//   bytes <hex pattern>        addresses matching a byte pattern (`..` is a wildcard byte)
//   info                       program path, SHA-256, image base and size
//   refs <hexaddr>...          every reference to each address, with its kind and function
//   dwords <hexaddr> <count>   little-endian 32-bit words from an address, each with the function it points into
//   batch <file>               one query per line of <file>, each under a `#### <line>` header
//@category BL2
import ghidra.app.decompiler.DecompInterface;
import ghidra.app.decompiler.DecompileResults;
import ghidra.app.script.GhidraScript;
import ghidra.program.model.address.Address;
import ghidra.program.model.data.StringDataInstance;
import ghidra.program.model.listing.Data;
import ghidra.program.model.listing.Function;
import ghidra.program.model.mem.MemoryBlock;
import ghidra.program.model.symbol.ExternalLocation;
import ghidra.program.model.symbol.ExternalManager;
import ghidra.program.model.symbol.Reference;
import ghidra.program.model.symbol.Symbol;

import java.io.PrintWriter;
import java.util.ArrayList;
import java.util.Arrays;
import java.util.Iterator;
import java.util.List;
import java.util.TreeSet;
import java.util.regex.Pattern;

public class Bl2Query extends GhidraScript {
    private PrintWriter out;

    @Override
    protected void run() throws Exception {
        String[] args = getScriptArgs();
        if (args.length < 2) {
            throw new IllegalArgumentException("usage: <output> <imports|strings|callers|decompile|bytes> ...");
        }
        String[] operands = Arrays.copyOfRange(args, 2, args.length);
        try (PrintWriter writer = new PrintWriter(args[0], "UTF-8")) {
            out = writer;
            if (args[1].equals("batch")) {
                for (String line : java.nio.file.Files.readAllLines(java.nio.file.Path.of(operands[0]))) {
                    String[] words = line.trim().split("\\s+", 2);
                    if (words[0].isEmpty() || words[0].startsWith("#")) {
                        continue;
                    }
                    out.printf("#### %s%n", line.trim());
                    String rest = words.length > 1 ? words[1] : "";
                    boolean whole = words[0].equals("strings") || words[0].equals("bytes");
                    query(words[0], whole ? new String[] {rest}
                            : rest.isEmpty() ? new String[0] : rest.split("\\s+"));
                }
            } else {
                query(args[1], operands);
            }
        }
    }

    private void query(String mode, String[] operands) throws Exception {
        switch (mode) {
            case "imports" -> imports();
            case "strings" -> strings(operands[0]);
            case "callers" -> callers(operands);
            case "decompile" -> decompile(operands);
            case "bytes" -> bytes(operands[0]);
            case "info" -> info();
            case "refs" -> refs(operands);
            case "dwords" -> dwords(operands[0], Integer.parseInt(operands[1]));
            default -> throw new IllegalArgumentException("unknown mode " + mode);
        }
    }

    private void info() {
        out.printf("path\t%s%nsha256\t%s%nbase\t%s%nmin\t%s%nmax\t%s%nfunctions\t%d%n",
                currentProgram.getExecutablePath(), currentProgram.getExecutableSHA256(),
                currentProgram.getImageBase(), currentProgram.getMinAddress(), currentProgram.getMaxAddress(),
                currentProgram.getFunctionManager().getFunctionCount());
    }

    private void dwords(String text, int count) throws Exception {
        Address address = toAddr(text);
        for (int i = 0; i < count; i++) {
            Address at = address.add(4L * i);
            int value = currentProgram.getMemory().getInt(at);
            Function target = getFunctionAt(toAddr(Integer.toUnsignedLong(value)));
            out.printf("%s\t%08x\t%s%n", at, value, target == null ? "-" : target.getName());
        }
    }

    private void refs(String[] addresses) {
        for (String text : addresses) {
            Address address = toAddr(text);
            for (Reference ref : getReferencesTo(address)) {
                Function function = getFunctionContaining(ref.getFromAddress());
                out.printf("%s\t%s\t%s\t%s%n", address, ref.getFromAddress(), ref.getReferenceType(),
                        function == null ? "-" : function.getName() + "@" + function.getEntryPoint());
            }
        }
    }

    private void imports() {
        out.printf("# %s base %s%n", currentProgram.getName(), currentProgram.getImageBase());
        for (MemoryBlock block : currentProgram.getMemory().getBlocks()) {
            out.printf("# block %s %s-%s%n", block.getName(), block.getStart(), block.getEnd());
        }
        ExternalManager externals = currentProgram.getExternalManager();
        for (String library : externals.getExternalLibraryNames()) {
            Iterator<ExternalLocation> locations = externals.getExternalLocations(library);
            while (locations.hasNext()) {
                ExternalLocation location = locations.next();
                Symbol symbol = location.getSymbol();
                int refs = 0;
                TreeSet<String> slots = new TreeSet<>();
                for (Reference ref : getReferencesTo(symbol.getAddress())) {
                    slots.add(ref.getFromAddress().toString());
                    for (Reference use : getReferencesTo(ref.getFromAddress())) {
                        refs++;
                    }
                }
                out.printf("%s\t%s\t%d\t%s%n", library, location.getLabel(), refs, String.join(",", slots));
            }
        }
    }

    private String functionsReferencing(Address address) {
        TreeSet<String> names = new TreeSet<>();
        for (Reference ref : getReferencesTo(address)) {
            Function function = getFunctionContaining(ref.getFromAddress());
            names.add(function == null ? "?" + ref.getFromAddress()
                    : function.getName() + "@" + function.getEntryPoint());
        }
        return String.join(",", names);
    }

    private void strings(String regex) {
        Pattern pattern = Pattern.compile(regex);
        for (Data data : currentProgram.getListing().getDefinedData(true)) {
            if (!data.hasStringValue()) {
                continue;
            }
            String value = StringDataInstance.getStringDataInstance(data).getStringValue();
            if (value != null && pattern.matcher(value).find()) {
                out.printf("%s\t%s\t%s%n", data.getAddress(), value.replace("\n", "\\n"),
                        functionsReferencing(data.getAddress()));
            }
        }
    }

    private void callers(String[] addresses) {
        for (String text : addresses) {
            Address address = toAddr(text);
            out.printf("%s\t%s%n", address, functionsReferencing(address));
        }
    }

    private void decompile(String[] addresses) throws Exception {
        DecompInterface decompiler = new DecompInterface();
        decompiler.openProgram(currentProgram);
        for (String text : addresses) {
            Function function = getFunctionContaining(toAddr(text));
            if (function == null) {
                out.printf("%n// ==== no function contains %s%n", text);
                continue;
            }
            DecompileResults result = decompiler.decompileFunction(function, 180, monitor);
            out.printf("%n// ==== %s @ %s%n", function.getName(true), function.getEntryPoint());
            out.println(result.decompileCompleted() ? result.getDecompiledFunction().getC()
                    : "// decompile failed: " + result.getErrorMessage());
        }
        decompiler.dispose();
    }

    private void bytes(String pattern) throws Exception {
        String[] parts = pattern.trim().split("\\s+");
        byte[] values = new byte[parts.length];
        byte[] masks = new byte[parts.length];
        for (int i = 0; i < parts.length; i++) {
            boolean wild = parts[i].equals("..") || parts[i].equals("??");
            values[i] = wild ? 0 : (byte) Integer.parseInt(parts[i], 16);
            masks[i] = wild ? 0 : (byte) 0xff;
        }
        List<Address> hits = new ArrayList<>();
        Address start = currentProgram.getMinAddress();
        while (start != null) {
            Address hit = currentProgram.getMemory().findBytes(start, currentProgram.getMaxAddress(),
                    values, masks, true, monitor);
            if (hit == null) {
                break;
            }
            hits.add(hit);
            start = hit.next();
        }
        for (Address hit : hits) {
            Function function = getFunctionContaining(hit);
            out.printf("%s\t%s%n", hit, function == null ? "-" : function.getName() + "@" + function.getEntryPoint());
        }
    }
}
