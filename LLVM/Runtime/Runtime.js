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

    load().then(function (loaded) {
        const exitCode = loaded.instance.exports.main();
        if (!isWebPage) {
            process.exitCode = exitCode;
        }
    }).catch(function (error) {
        outputLine("The program could not run: " + error.message);
        if (!isWebPage) {
            process.exitCode = 1;
        }
    });
})();
