#include "editor.hpp"

int main(int argc,char** argv) {
    // GTK may initialize a GL context even with the software renderer.
    g_setenv("GSK_RENDERER","cairo",FALSE);
    g_setenv("GDK_DISABLE","gl,vulkan",FALSE);
    g_setenv("LP_NUM_THREADS","1",FALSE); // Bound Mesa fallback workers on older GTK.
    if(argc==2 && std::string_view(argv[1])=="--version") { std::puts(DD_VERSION); return 0; }
    Editor editor;
    for(int i=1;i<argc;++i) editor.start_paths.emplace_back(argv[i]);
    g_set_application_name("數位暗房");
    auto* app=gtk_application_new("io.github.Laiting20021202.DigitalDarkroom",G_APPLICATION_NON_UNIQUE);
    g_signal_connect(app,"activate",G_CALLBACK(+[](GtkApplication* a,Editor* e){e->activate(a);}),&editor);
    int result=g_application_run(G_APPLICATION(app),1,argv);
    g_object_unref(app);
    return result;
}
