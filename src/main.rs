use std::env;
use std::process::ExitCode;

const HELP: &str = "Method Hell compiler (bootstrap)\n\
    Usage: hellc <check|build|run> <source.hell>\n\
    Compiler implementation pending. See SPEC.md.";

fn main() -> ExitCode {
    match env::args().nth(1).as_deref() {
        None | Some("--help" | "-h") => {
            println!("{HELP}");
            ExitCode::SUCCESS
        }
        Some("--version" | "-V") => {
            println!("hellc {}", env!("CARGO_PKG_VERSION"));
            ExitCode::SUCCESS
        }
        Some(command) => {
            eprintln!("hellc: command '{command}' is not implemented");
            ExitCode::FAILURE
        }
    }
}
