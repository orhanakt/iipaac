/*
 * main.c - Program entry point: parses command-line options and starts
 * the interactive interface, a script, a batch job or an experiment.
 *
 *   imgproc                               interactive menu
 *   imgproc IMAGE.pgm                     interactive, image preloaded
 *   imgproc --gui [IMAGE.pgm]             graphical interface (Windows)
 *   imgproc --script FILE                 run an operation script
 *   imgproc --batch SCRIPT OUTDIR IMG...  apply a script to many images
 *   imgproc --experiment [OUTDIR] [IMG...] noise-removal experiment
 *   imgproc --canny-study IMAGE [OUTDIR]  Canny threshold comparison
 *   imgproc --generate-samples [DIR]      write sample images
 *   imgproc --ops | --help | --version
 */
#include "experiment.h"
#include "gui.h"
#include "lab.h"
#include "samples.h"
#include "script.h"
#include "session.h"
#include "ui.h"
#include "memcheck.h"
#include "util.h"

#include <stdio.h>
#include <string.h>

#define IMGPROC_VERSION "1.0"

static void print_usage(const char *prog)
{
    printf("imgproc %s - Interactive Image Processing and Analysis (CS3005 Project 1)\n\n", IMGPROC_VERSION);
    printf("Usage:\n");
    printf("  %s                                 start the interactive menu\n", prog);
    printf("  %s IMAGE.pgm                       interactive menu with IMAGE loaded\n", prog);
    printf("  %s --gui [IMAGE.pgm]               graphical interface (Windows only)\n", prog);
    printf("  %s --script FILE                   run an operation script\n", prog);
    printf("  %s --batch SCRIPT OUTDIR IMG...    apply SCRIPT to every image\n", prog);
    printf("  %s --verify-experiment [RESULTS]       check recorded results without rewriting them\n", prog);
    printf("  %s --experiment [OUTDIR] [IMG...]  salt-and-pepper filter experiment\n", prog);
    printf("        (default images: data/smooth.pgm data/edges.pgm data/texture.pgm)\n");
    printf("  %s --photo-study [OUTDIR]          photo comparison and median benchmark\n", prog);
    printf("  %s --canny-study [IMAGE] [OUTDIR]  Canny threshold comparison\n", prog);
    printf("  %s --generate-samples [DIR]        write sample images (default: data)\n", prog);
    printf("  %s --ops                           list operations and script commands\n", prog);
    printf("  %s --help | --version\n", prog);
}

static int ensure_samples(void)
{
    char err[ERR_LEN];
    if (util_file_exists("data/smooth.pgm") && util_file_exists("data/edges.pgm") && util_file_exists("data/scene.pgm") &&
        util_file_exists("data/texture.pgm")) {
        return 1;
    }
    printf("Sample images not found - generating them in data/\n");
    return samples_generate("data", err, sizeof err) >= 3;
}

int main(int argc, char **argv)
{
    char err[ERR_LEN];
    const char *prog = "imgproc";

    memcheck_begin("imgproc");

    if (argc < 2) {
        return ui_run(NULL);
    }
    if (strcmp(argv[1], "--help") == 0 || strcmp(argv[1], "-h") == 0) {
        print_usage(prog);
        return 0;
    }
    if (strcmp(argv[1], "--version") == 0) {
        printf("imgproc %s\n", IMGPROC_VERSION);
        return 0;
    }
    if (strcmp(argv[1], "--gui") == 0) {
        int rc;
        if (!gui_available()) {
            fprintf(stderr, "error: the graphical interface needs Windows; "
                            "start %s without options for the console menu\n", prog);
            return 2;
        }
        rc = gui_run(argc > 2 ? argv[2] : NULL);
        if (rc != 0) {
            fprintf(stderr, "error: the main window could not be created\n");
        }
        return rc;
    }
    if (strcmp(argv[1], "--ops") == 0) {
        command_print_help();
        return 0;
    }
    if (strcmp(argv[1], "--generate-samples") == 0) {
        const char *dir = argc > 2 ? argv[2] : "data";
        int n = samples_generate(dir, err, sizeof err);
        if (n < 8) {
            fprintf(stderr, "error: %s\n", err);
            return 1;
        }
        printf("%d sample images written to %s\n", n, dir);
        return 0;
    }
    if (strcmp(argv[1], "--script") == 0) {
        Session s;
        ScriptContext ctx;
        int ok;
        if (argc < 3) {
            fprintf(stderr, "error: --script needs a file name\n");
            return 2;
        }
        session_init(&s);
        script_context_init(&ctx);
        ok = script_run_file(&s, argv[2], &ctx, err, sizeof err);
        if (!ok) {
            fprintf(stderr, "error: %s\n", err);
        } else {
            printf("Script finished successfully.\n");
        }
        session_free(&s);
        return ok ? 0 : 1;
    }
    if (strcmp(argv[1], "--batch") == 0) {
        int done;
        if (argc < 5) {
            fprintf(stderr, "error: usage: --batch SCRIPT OUTDIR IMAGE...\n");
            return 2;
        }
        done = batch_run(argv[2], argv[3], argv + 4, argc - 4);
        return done == argc - 4 ? 0 : 1;
    }
    if (strcmp(argv[1],"--verify-experiment") == 0) {
        if (argc > 3) return 2;
        if (!experiment_verify(argc == 3 ? argv[2] : "results",err,sizeof err)) {
            fprintf(stderr,"Verification failed: %s\n",err);
            return 1;
        }
        return 0;
    }
    if (strcmp(argv[1], "--experiment") == 0) {
        ExperimentConfig cfg;
        const char *defaults[3] = { "data/smooth.pgm", "data/edges.pgm", "data/texture.pgm" };
        const char *outdir = argc > 2 ? argv[2] : "results";
        int ok;
        experiment_default_config(&cfg);
        if (argc > 3) {
            ok = experiment_run(&cfg, outdir, (const char **)(argv + 3), argc - 3, err, sizeof err);
        } else {
            if (!ensure_samples()) {
                fprintf(stderr, "error: could not create sample images\n");
                return 1;
            }
            ok = experiment_run(&cfg, outdir, defaults, 3, err, sizeof err);
            if (ok) {
                char cdir[PATH_LEN];
                util_path_join(cdir, sizeof cdir, outdir, "canny");
                ok = experiment_canny("data/scene.pgm", cdir, err, sizeof err);
            }
        }
        if (!ok) {
            fprintf(stderr, "error: %s\n", err);
            return 1;
        }
        return 0;
    }
    if (strcmp(argv[1], "--photo-study") == 0) {
        const char *dir = argc > 2 ? argv[2] : "results/photos";
        if (!lab_study(dir, err, sizeof err)) {
            fprintf(stderr, "error: %s\n", err);
            return 1;
        }
        printf("Photographic study written to %s (plan.txt, photos.csv, speed.csv)\n", dir);
        return 0;
    }
    if (strcmp(argv[1], "--canny-study") == 0) {
        const char *img = argc > 2 ? argv[2] : "data/scene.pgm";
        const char *outdir = argc > 3 ? argv[3] : "results/canny";
        if (argc <= 2 && !ensure_samples()) {
            return 1;
        }
        if (!experiment_canny(img, outdir, err, sizeof err)) {
            fprintf(stderr, "error: %s\n", err);
            return 1;
        }
        return 0;
    }
    if (argv[1][0] == '-' && argv[1][1] == '-') {
        fprintf(stderr, "error: unknown option '%s'\n\n", argv[1]);
        print_usage(prog);
        return 2;
    }
    return ui_run(argv[1]);
}
