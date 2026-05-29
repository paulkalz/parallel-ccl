#define STBI_MAX_DIMENSIONS 1000000
#define STB_IMAGE_IMPLEMENTATION
#include "../lib/stb_image.h"
#define STB_IMAGE_WRITE_IMPLEMENTATION
#include "../lib/stb_image_write.h"
#include <stdio.h>
#include <stdlib.h>
#include <stdbool.h>
#include <omp.h>

// PARALLEL (first Iteration parallel with merge, second iteration trivially parallel)

// This struct contains the image dimensions, also an array of the image values (0 = background, 1 = objects)
typedef struct {
    int width, height, size;
    unsigned char *data; // char is smaller than int (we only use 0 to 255)
} BinaryImage;

BinaryImage* load_binary_image(const char* filename, bool debug) {
    int width, height, channels;
    
    // only use channel 1 for grayscale
    unsigned char *raw_data = stbi_load(filename, &width, &height, &channels, 1);
    
    if (!raw_data) {
        fprintf(stderr, "Image '%s' could not be loaded.\n", filename);
        fprintf(stderr, "Reason: %s\n", stbi_failure_reason());
        return NULL;
    }

    BinaryImage *img = malloc(sizeof(BinaryImage));
    img->width = width;
    img->height = height;
    img->size = width * height;
    img->data = raw_data;

    // normalization
    for (int i = 0; i < width * height; i++) {
        img->data[i] = (img->data[i] > 0) ? 1 : 0;
    }

    if (debug) {
        printf("[DEBUG] Image loaded: %dx%d px\n", width, height);
        printf("[DEBUG] Pixel-Matrix:\n");
        for (int y = 0; y < height; y++) {
            for (int x = 0; x < width; x++) {
                int curr = y * img->width + x;
                if (img->data[curr] == 0) {
                    printf("  . "); 
                } else {
                    printf("%3d ", img->data[curr]);
                }
            }
            printf("\n");
        }
    }

    return img;
}

void save_labeled_image(const char* filename, int *labels, int width, int height, int next_label) {
    // 3 channels (RGB)
    unsigned char *rgb_img = malloc(width * height * 3);

    // 3 bytes per label (R,G,B)
    unsigned char *palette = malloc(next_label * 3);
    
    // background (label 0) is black
    palette[0] = 0; palette[1] = 0; palette[2] = 0;

    // random colors for the other labels
    for (int i = 1; i < next_label; i++) {
        palette[i*3 + 0] = rand() % 200 + 55; // red
        palette[i*3 + 1] = rand() % 200 + 55; // green
        palette[i*3 + 2] = rand() % 200 + 55; // blue
    }

    // color the image
    for (int i = 0; i < width * height; i++) {
        int label = labels[i];
        rgb_img[i*3 + 0] = palette[label*3 + 0];
        rgb_img[i*3 + 1] = palette[label*3 + 1];
        rgb_img[i*3 + 2] = palette[label*3 + 2];
    }

    stbi_write_png(filename, width, height, 3, rgb_img, width * 3);

    free(palette);
    free(rgb_img);
    printf("[INFO] colored image saved at: %s\n", filename);
}

void free_binary_image(BinaryImage *img) {
    if (img) {
        if (img->data) stbi_image_free(img->data);
        free(img);
    }
}

bool check_img(BinaryImage *img, int *labels) { // TODO check could be parallelized
    bool found_error = false;
    int width = img->width;
    int height = img->height;

    for (int y = 0; y < height; y++) {
        for (int x = 0; x < width; x++) {
            int curr = y * width + x;
            unsigned char original_val = img->data[curr];
            int current_label = labels[curr];

            if (original_val == 1 && current_label == 0) {
                found_error = true;
                //printf("object is labled as bg: %d x, %d y\n", x, y);
                continue; 
            }

            if (original_val == 0 && current_label != 0) {
                found_error = true;
                //printf("bg is labled as object: %d x, %d y\n", x, y);
                continue;
            }

            if (labels[curr] != 0) { // only check for pixels of objects
                // find labels for all 8 neighbours of curr
                int left = (x > 0) ? labels[curr - 1] : 0; // pixel left of curr
                int right = (x < width - 1) ? labels[curr + 1] : 0; // pixel right of curr
                int up = (y > 0) ? labels[curr - width] : 0; // pixel over curr
                int down = (y < height - 1) ? labels[curr + width] : 0; // pixel under curr
                int up_left = (y > 0 && x > 0) ? labels[curr - width - 1] : 0; // pixel diagonal left over curr
                int up_right = (y > 0 && x < width - 1) ? labels[curr - width + 1] : 0; // pixel diagonal right over curr
                int down_left = (y < height - 1 && x > 0) ? labels[curr + width - 1] : 0; // pixel diagonal left under curr
                int down_right = (y < height - 1 && x < width - 1) ? labels[curr + width + 1] : 0; // pixel diagonal right under curr

                int neighbours[8] = {left, right, up, down, up_left, up_right, down_left, down_right};
                for (int i = 0; i < 8; i++) { // check all neighbours
                    if (neighbours[i] != 0 && neighbours[i] != labels[curr]) { // neighbour belongs to an object, but to an different than curr => error
                        found_error = true;
                        //printf("different labels for same object at: %d x, %d y\n", x, y);
                    }
                }
            }

        } // for width
    } // for height
    return found_error;
}

int find(int *parent, int x) { // returns the label of the group of x
    int root = x;
    while (root != parent[root]) { // finds the root
        root = parent[root];
    }

    // Path compression makes the tree wider but less deep (https://www.geeksforgeeks.org/dsa/union-by-rank-and-path-compression-in-union-find-algorithm/)
    //while(x != root) {
    //    int next = parent[x];
    //    parent[x] = root;
    //    x = next;
    //}

    return root;
}

void unite(int *parent, int *rank, int x, int y) { // combines trees x and y
    x = find(parent, x);
    y = find(parent, y);
    if (x != y) { // if they are not in the same set/tree
        #pragma omp critical
        {
            x = find(parent, x); // this double check ensures the uion is possible without overwriting
            y = find(parent, y); // when uniting x and y need to be roots (the last thread could have changed that)
            if(x != y) {
                // union by rank
                if(rank[x] < rank[y]) {
                    parent[x] = y;
                } else if (rank[x] > rank[y]) {
                    parent[y] = x;
                } else {
                    parent[y] = x;
                    rank[x]++;
                }
            }
        }
    }
}

int main(int argc, char *argv[]) {
    char *img_name = "./img/30kx30k.png"; // default image
    // libary check (s->img_x * s->img_y * s->img_n < (1 << 30)) allows max 1,073,741,824 pixel (for grayscale images) 32767 x 32767 is max size

    if (argc > 1) {
        img_name = argv[1]; // first argument is the image_file
    }

    bool debug = false;
    bool save_colored_img = true;
    double start, end;

    BinaryImage *img = load_binary_image(img_name, debug);
    if (!img) return 1;
    printf("[INFO] Using image: %s\n", img_name);

    // setting up union-find data structure

    int *labels = calloc(img->size, sizeof(int)); // stores the label of every pixel (initialized with 0 = background)

    int *parent = malloc(img->size * sizeof(int)); // stores labels as trees (trees are created, when union() is called) // (max size = number of labels = img->size/2)
    for (int i = 0; i < img->size; i++) { // every pixel is initialized as its own parent
        parent[i] = i;
    }

    int *rank = calloc(img->size, sizeof(int)); // for union by rank

    int next_label = 1; // labels for objects (0 = background)

    start = omp_get_wtime();

    #pragma omp parallel
    {
        int t_id = omp_get_thread_num();
        int num_t = omp_get_num_threads();

        int num_threads = omp_get_num_threads();

        int chunk = img->height / num_threads; // iterations per thread

        #pragma omp for schedule(static, chunk)
        for (int y = 0; y < img->height; y++) {
            for (int x = 0; x < img->width; x++) {
                int curr = y * img->width + x;

                if (img->data[curr] == 1) { // white pixel
                    int left = (x > 0) ? labels[curr -1] : 0; // pixel left of curr
                    int up = (y > 0) ? labels[curr - img->width] : 0; // pixel over curr
                    int up_left = (y > 0 && x > 0) ? labels[curr - img->width - 1] : 0; // pixel diagonal left over curr
                    int up_right = (y > 0 && x < img->width - 1) ? labels[curr - img->width + 1] : 0; // pixel diagonal right over curr

                    int min_label = 0;

                    int neighbours[4] = {left, up, up_left, up_right};
                    for (int i = 0; i < 4; i++) { // find smallest label of the neighbours
                        if (neighbours[i] != 0) {
                            if (min_label == 0 || neighbours[i] < min_label) {
                                min_label = neighbours[i];
                            }
                        }
                    }

                    if (min_label == 0) { // no connection to known objects
                        int local_label; // assure that every object gets an unique label
                        #pragma omp atomic capture
                        local_label = next_label++;

                        labels[curr] = local_label; // new object gets new label
                        parent[local_label] = local_label;
                    }
                    else { // curr is connected to an existing object
                        labels[curr] = min_label;

                        for (int i = 0; i < 4; i++) { // all neigbours are united (now belong to same object)
                            if (neighbours[i] != 0 && neighbours[i] != min_label) {
                                unite(parent, rank, min_label, neighbours[i]); // unite includes a critical region
                            }
                        }
                    }
                } // if white pixel

            } // for width
        } // for height (parallel) -> implicit barrier

        #pragma omp for
        for (int y = 0; y < img->height; y += chunk) {
            for (int x = 0; x < img->width; x++) {
                int curr = y * img->width + x;
                if (img->data[curr] == 0) continue; // ignore background

                int neighbours_up[3] = {
                    (x > 0) ? curr - img->width - 1 : -1, // up left
                    curr - img->width, // up
                    (x < img->width - 1) ? curr - img->width + 1 : -1 // up right
                };

                for (int i = 0; i < 3; i++) {
                    int up_id = neighbours_up[i];
                    if (up_id != -1 && img->data[up_id] == 1) {
                        unite(parent, rank, labels[curr], labels[up_id]); // unite includes a critical region
                    }
                }
            }
        }
    
        // correct labels after union
        #pragma omp for
        for (int i = 0; i < img->size; i++) {
            if (labels[i] > 0) { // if pixel belongs to an object
                labels[i] = find(parent, labels[i]); // set pixel-label to root-label of this object
            }
        }
    } // end parallel


    end = omp_get_wtime();
    printf("Execution time: %f seconds\n", end - start);

    if (debug) {
        printf("\n[DEBUG] final labels:\n");
        for (int y = 0; y < img->height; y++) {
            for (int x = 0; x < img->width; x++) {
                int curr = y * img->width + x;
                if (labels[curr] == 0) {
                    printf("  . "); 
                } else {
                    printf("%3d ", labels[curr]);
                }
            }
            printf("\n");
        }
    }

    bool found_error = check_img(img, labels);
    printf("Result is %s.\n", found_error ? "incorrect" : "correct");

    if (img->size < 20000 * 20000 + 1 && save_colored_img) {
        char filename[256];
        sprintf(filename, "colored-%s", img_name);  
        save_labeled_image(filename, labels, img->width, img->height, next_label);
    } else {
        printf("Image is too large to save a colored version.");
    }
    

    free_binary_image(img);
    return 0;
}
// compile with: gcc -fopenmp -lm -O3 parallel_ccl.c -o parallel_ccl

