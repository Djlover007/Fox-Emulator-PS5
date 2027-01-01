// Startet Fox C64 aus dem Homebrew-Menue (websrv)
async function main() {
    return {
        mainText: 'Fox C64',
        secondaryText: 'C64-Emulator, Design by Mr.Fox',
        onclick: async () => ({
            path: window.workingDir + '/eboot.elf',
            cwd: window.workingDir,
            env: { FOXC64_HOME: window.workingDir }
        })
    };
}
