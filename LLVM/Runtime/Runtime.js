/*
    Runs a Quorum program built for WebAssembly, in a web page or in Node.js.
    It has the functions that the program calls, which other platforms get from
    Runtime.c. When adding one, also add its name to WebAssemblyFunctions.txt.

    The program has to be beside this file, with the same name: Program.js runs
    Program.wasm.
*/
(function () {
    "use strict";
    const isWebPage = typeof document !== "undefined";
    const script = isWebPage ? document.currentScript.src : __filename;
    const program = script.replace(/\.js$/, ".wasm");

    function outputLine(line) {
        console.log(line);
        if (isWebPage) {
            const paragraph = document.createElement("p");
            paragraph.textContent = line;
            document.getElementById("output").append(paragraph);
        }
    }

    // Numbers from the smallest up to, but not including, the largest are
    // written out in full. Others have an exponent, such as 1.0E10.
    const SMALLEST_PLAIN_NUMBER = 0.001;
    const LARGEST_PLAIN_NUMBER = 10000000;

    // Writes a number exactly as Java does.
    function numberToText(value) {
        if (Number.isNaN(value)) {
            return "NaN";
        }
        const sign = value < 0 || Object.is(value, -0) ? "-" : "";
        const size = Math.abs(value);
        if (size === Infinity) {
            return sign + "Infinity";
        }
        if (size === 0 || (size >= SMALLEST_PLAIN_NUMBER && size < LARGEST_PLAIN_NUMBER)) {
            const plain = String(size);
            return sign + (plain.includes(".") ? plain : plain + ".0");
        }
        // JavaScript finds the fewest digits, as Java does, but Java always
        // writes at least two, such as 1.0E10.
        const shortest = size.toExponential();
        const written = shortest.includes(".") ? shortest : size.toExponential(1);
        const [digits, exponent] = written.split("e");
        return sign + digits + "E" + Number(exponent);
    }

    // Thrown to end the program after its error has been output.
    const PROGRAM_STOPPED = new Error("The program stopped.");

    // Outputs Java's error for dividing by zero, and ends the program.
    function stopDividingByZero(line) {
        outputLine("Error: Divide By Zero Error: An error occurred while attempting to divide by zero.");
        outputLine("   line: " + line);
        throw PROGRAM_STOPPED;
    }

    // The program, once it has loaded.
    let instance;

    const functions = {
        // Outputs an integer and ends the line.
        Quorum_Output_Integer(value) {
            outputLine(String(value));
        },

        // Outputs true or false and ends the line.
        Quorum_Output_Boolean(value) {
            outputLine(value === 0 ? "false" : "true");
        },

        // Outputs a number, written exactly as on Java, and ends the line.
        Quorum_Output_Number(value) {
            outputLine(numberToText(value));
        },

        // Divides integers and drops any fraction. "| 0" keeps 32 bits.
        Quorum_Divide_Integers(left, right, line) {
            if (right === 0) {
                stopDividingByZero(line);
            }
            return Math.trunc(left / right) | 0;
        },

        // Finds what is left after dividing integers.
        Quorum_Modulus_Integers(left, right, line) {
            if (right === 0) {
                stopDividingByZero(line);
            }
            return (left % right) | 0;
        },

        // Outputs an error from the garbage collector, and ends the program.
        // The message is in the program's memory.
        Quorum_Stop_With_Message(message, size) {
            const bytes = new Uint8Array(instance.exports.memory.buffer, message, size);
            outputLine("Error: " + new TextDecoder().decode(bytes));
            throw PROGRAM_STOPPED;
        },

        // The time now, for measuring how long a collection takes.
        Quorum_Get_Milliseconds() {
            return performance.now();
        },

        // Outputs how much memory the program used, as Collector.c does.
        Quorum_Output_Memory_Use(inUse, mostInUse, fromPlatform, totalMade, collections, longestPause) {
            outputLine("Memory in use at the end: " + inUse + " bytes");
            outputLine("Most memory in use: " + mostInUse + " bytes");
            outputLine("Memory from the platform: " + fromPlatform + " bytes");
            outputLine("Memory made in total: " + totalMade + " bytes");
            outputLine("Collections: " + collections);
            outputLine("Longest pause: " + longestPause.toFixed(3) + " milliseconds");
        }
    };

    function load() {
        const imports = { env: functions };
        if (isWebPage) {
            // Compiles the program while it's still downloading.
            return WebAssembly.instantiateStreaming(fetch(program), imports);
        }
        return WebAssembly.instantiate(require("fs").readFileSync(program), imports);
    }

    // Only programs built with REPORT_MEMORY have this.
    function reportMemory() {
        if (instance !== undefined && instance.exports.Quorum_Report_Memory) {
            instance.exports.Quorum_Report_Memory();
        }
    }

    load().then(function (loaded) {
        instance = loaded.instance;
        const exitCode = instance.exports.main();
        reportMemory();
        if (!isWebPage) {
            process.exitCode = exitCode;
        }
    }).catch(function (error) {
        if (error === PROGRAM_STOPPED) {
            reportMemory();
            return;
        }
        outputLine("The program could not run: " + error.message);
        if (!isWebPage) {
            process.exitCode = 1;
        }
    });
})();
