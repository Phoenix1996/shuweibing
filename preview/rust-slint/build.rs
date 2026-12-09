fn main() {
    let configuration = slint_build::CompilerConfiguration::new()
        .with_style("fluent-light".into())
        .embed_resources(slint_build::EmbedResourcesKind::EmbedFiles);
    slint_build::compile_with_config("panel.slint", configuration)
        .expect("compile the shared Slint interface");
}
