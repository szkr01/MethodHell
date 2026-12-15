use std::process::Command;

#[test]
fn help_and_version_succeed() {
    for arg in ["--help", "--version"] {
        let output = Command::new(env!("CARGO_BIN_EXE_hellc"))
            .arg(arg)
            .output()
            .unwrap();
        assert!(output.status.success());
        assert!(!output.stdout.is_empty());
    }
}

#[test]
fn unfinished_commands_fail() {
    for arg in ["check", "build", "run"] {
        let output = Command::new(env!("CARGO_BIN_EXE_hellc"))
            .args([arg, "examples/hello.hell"])
            .output()
            .unwrap();
        assert!(!output.status.success());
        assert!(!output.stderr.is_empty());
    }
}
