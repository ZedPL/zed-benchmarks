fn main() {
    println!("cargo:rerun-if-changed=../schema/bench.proto");
    buffa_build::Config::new()
        .files(&["../schema/bench.proto"])
        .includes(&["../schema"])
        .generate_views(true)
        .lazy_views(true)
        .generate_json(false)
        .reflect_mode(buffa_build::ReflectMode::Off)
        .compile()
        .expect("buffa_build failed to compile ../schema/bench.proto");
}
