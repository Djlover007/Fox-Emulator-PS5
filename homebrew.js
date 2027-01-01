// Startet Fox Emulator PS5 aus dem Homebrew-Menue (websrv)
async function main() {
    return {
        mainText: 'Fox Emulator PS5',
        secondaryText: 'C64, PS1 und PS2, Design by Mr.Fox',
        onclick: async () => ({
            path: window.workingDir + '/eboot.elf',
            cwd: window.workingDir,
            env: { FOXC64_HOME: window.workingDir }
        })
    };
}
