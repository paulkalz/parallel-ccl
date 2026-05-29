#define STBI_MAX_DIMENSIONS 1000000
#define STB_IMAGE_IMPLEMENTATION
#include "../lib/stb_image.h"
#define STB_IMAGE_WRITE_IMPLEMENTATION
#include "../lib/stb_image_write.h"
#include <stdio.h>
#include <stdlib.h>
#include <stdbool.h>
#include <omp.h>

// PARemSP Implementation

// This struct contains the image dimensions, also an array of the image values (0 = background, 1 = objects)
typedef struct {
    int width, height, size;
    unsigned char *data; // char is smaller than int (we only use 0 to 255)
} BinaryImage;

BinaryImage* load_binary_image(const char* filename) {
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

    //stbi_image_free(raw_data);
    return img;
}

BinaryImage* generate_binary_image(int width, int height) {
    BinaryImage *img = malloc(sizeof(BinaryImage));
    if (!img) return NULL;

    img->width = width;
    img->height = height;
    img->size = width * height;
    img->data = malloc(img->size);

    if (!img->data) {
        free(img);
        return NULL;
    }

    for (int i = 0; i < img->size; i++) {
        img->data[i] = ((float)rand() / (float)RAND_MAX < 0.5) ? 1 : 0;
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
    if (x != y) { // if they are not in the same set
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
int merge(int *parent, int x, int y) { // returns root of united tree
    int root_x = x;
    int root_y = y;
    while (parent[root_x] != parent[root_y]) {
        if (parent[root_x] > parent[root_y]) {
            if (root_x == parent[root_x]) {
                parent[root_x] = parent[root_y];
                return parent[root_x];
            }
            int z = parent[root_x];
            parent[root_x] = parent[root_y];
            root_x = z;
        }
        else {
            if (root_y == parent[root_y]) {
                parent[root_y] = parent[root_x];
                return parent[root_x];
            }
            int z = parent[root_y];
            parent[root_y] = parent[root_x];
            root_y = z;
        }
    }
    return parent[root_x];
}

omp_lock_t *lock_array;

int merger(int *parent, int x, int y) { // parallel implementation of Rem's Algorithm // returns root of united tree
    int root_x = x;
    int root_y = y;
    int success, z;
    while (parent[root_x] != parent[root_y]) { // trees are not combined
        if (parent[root_x] > parent[root_y]) {
            if (root_x == parent[root_x]) { // root found
                omp_set_lock(&(lock_array[root_x]));
                success = 0;
                if (root_x == parent[root_x]) { // check again
                    parent[root_x] = parent[root_y]; // set y as new combined root
                    success = 1;
                }
                omp_unset_lock(&(lock_array[root_x]));
                if (success == 1) {
                    break;
                }
            }
            z = parent[root_x];
            parent[root_x] = parent[root_y]; // x is added to the y branch
            root_x = z; // look at the node above x
        }
        else {
            if (root_y == parent[root_y]) {
                omp_set_lock(&(lock_array[root_y]));
                success = 0;
                if (root_y == parent[root_y]) {
                    parent[root_y] = parent[root_x];
                    success = 1;
                }
                omp_unset_lock(&(lock_array[root_y]));
                if (success == 1) {
                    break;
                }
            }
            z = parent[root_y];
            parent[root_y] = parent[root_x];
            root_y = z;
        }
    }
    return parent[root_x];
}

void flatten(int *parent, int count) {
    int k = 1;
    for (int i = 1; i <= count; i++) { // for each label
        if (parent[i] < i) { // parent is smaller (not root & not child of bigger label) // the parent was already flattend (p[p[i]] is a final root) -> ensures max tree depth of 1
            parent[i] = parent[parent[i]]; // move label up one layer in its tree
        }
        else { // label is root or child of bigger label
            parent[i] = k; // if root nothing happens, else begin a new tree with this label as root
            k++;
        }
    }
}

int main(int argc, char *argv[]) {
    char *img_name = "./img/30kx30k.png"; // default_image
    // libary check (s->img_x * s->img_y * s->img_n < (1 << 30)) allows max 1,073,741,824 pixel (for grayscale images) 32767 x 32767 is max size

    if (argc > 1) {
        img_name = argv[1]; // first argument is the image_file
    }
    double start, end;

    BinaryImage *img = load_binary_image(img_name);
    //BinaryImage *img = generate_binary_image(40000, 40000);
    if (!img) return 1;
    printf("[INFO] Using image: %s\n", img_name);

    lock_array = (omp_lock_t *)calloc(img->size, sizeof(omp_lock_t));
    for (int i = 0; i < img->size; i++) {
        omp_init_lock(&(lock_array[i]));
    }

    // setting up union-find data structure

    int *labels = calloc(img->size, sizeof(int)); // stores the label of every pixel (initialized with 0 = background)

    int *parent = malloc(img->size * sizeof(int)); // stores labels as trees (trees are created, when union() is called) // (max size = number of labels = img->size/2)
    for (int i = 0; i < img->size; i++) { // every pixel is initialized as its own parent
        parent[i] = i;
    }

    //int *rank = calloc(img->size, sizeof(int)); // for union by rank

    int global_max_label = 0;
    
    int numiter = img->height / 2;
    if((img->height % 2) == 1) {
        numiter++;
    }

    start = omp_get_wtime();

    #pragma omp parallel
    {
        int t_id = omp_get_thread_num();
        int num_threads = omp_get_num_threads();

        int chunk = numiter / num_threads; // iterations per thread
        int remainder = numiter % num_threads;
        int size = 2 * chunk; // rows per thread = height of a chunk in rows
        int start = t_id * chunk * 2; // start index of this thread
        int count = start * img->width; // is the range of labels for a chunk (would only have to be half of the current amount, but the paper defines it like this)
        int next_label = count + 1; // start from 1

        // scan_ARemSP
        #pragma omp for schedule(static, chunk)
        for (int y = 0; y < img->height; y += 2) {
            if ((y == start) || ((y-start) == (num_threads * chunk * 2))) { // if this is the first line of a new chunk/thread (the second part of the or is for the last chunk consisting of the remaining rows, processed by thread 0)
                next_label = y * img->width + 1; // set labels from a unique range
            }
            for (int x = 0; x < img->width; x++) {
                int e_id = y * img->width + x; // curr
                int d_id = e_id - 1; // pixel left of curr
                int b_id = e_id - img->width; // pixel over curr
                int a_id = e_id - img->width - 1; // pixel diagonal left over curr
                int c_id = e_id - img->width + 1; // pixel diagonal right over curr
                int g_id = e_id + img->width; // pixel under curr
                int f_id = e_id + img->width - 1; // pixel diagonal left under curr

                // 1 if pixel is in image and is object, otherwise 0
                int e = img->data[e_id]; // curr
                int d = (x > 0) ? img->data[d_id] : 0; // pixel left of curr
                int b = (y > 0) ? img->data[b_id] : 0; // pixel over curr
                int a = (y > 0 && x > 0) ? img->data[a_id] : 0; // pixel diagonal left over curr
                int c = (y > 0 && x < img->width - 1) ? img->data[c_id] : 0; // pixel diagonal right over curr
                int g = (y < img->height - 1) ? img->data[g_id] : 0; // pixel under curr
                int f = (y < img->height - 1 && x > 0) ? img->data[f_id] : 0; // pixel diagonal left under curr

                if ((y == start) || ((y-start) == (num_threads * chunk * 2))) { // in the first line we ignore labels above (because every pixel starts with label 0)
                    if (e == 1) {
                        if (d == 1) {
                            labels[e_id] = labels[d_id]; 
                        }
                        else {
                            if (f == 1) {
                                labels[e_id] = labels[f_id];
                            }
                            else {
                                labels[e_id] = next_label;
                                parent[next_label] = next_label;
                                next_label++;
                            }
                        }
                        if (g == 1) {
                            labels[g_id] = labels[e_id];
                        }
                    }
                    else {
                        if (g == 1) {
                            if (d == 1) {
                                labels[g_id] = labels[d_id];
                            }
                            else {
                                if (f == 1) {
                                    labels[g_id] = labels[f_id];
                                }
                                else {
                                    labels[g_id] = next_label;
                                    parent[next_label] = next_label;
                                    next_label++;
                                }
                            }
                        }
                    }
                }
                else { // not the first line of the chunk
                    //if(y > img->height-20 && x == 0) {printf("Thread %d bearbeitet die zeile y=%d als nicht-startzeile y-start=%d, threads*chunk*2=%d\n", omp_get_thread_num(), y, y-start, num_threads * chunk * 2);}
                    if (e == 1) { // white pixel
                        if (d == 0) { // left is no object
                            if (b == 1) { // object over curr
                                labels[e_id] = labels[b_id];
                                if (f == 1) { // object left under curr
                                    merge(parent, labels[e_id], labels[f_id]);
                                }
                            }
                            else { // no object over curr
                                if (f == 1) { // object left under curr
                                    labels[e_id] = labels[f_id];
                                    if (a == 1) {
                                        merge(parent, labels[e_id], labels[a_id]); // in the paper we have here: merge(parent, labels[a]); I believe this is a mistake in the pseudocode
                                    }
                                    if (c == 1) {
                                        merge(parent, labels[e_id], labels[c_id]);
                                    }
                                }
                                else {
                                    if (a == 1) {
                                        labels[e_id] = labels[a_id];
                                        if (c == 1) {
                                            merge(parent, labels[e_id], labels[c_id]);
                                        }
                                    }
                                    else {
                                        if (c == 1) {
                                            labels[e_id] = labels[c_id];
                                        } 
                                        else {
                                            labels[e_id] = next_label;
                                            parent[next_label] = next_label;
                                            next_label++;
                                        }
                                    }
                                }
                            }
                        }
                        else {
                            labels[e_id] = labels[d_id];
                            if (b == 0) {
                                if (c == 1) {
                                    merge(parent, labels[e_id], labels[c_id]);
                                }
                            }
                        }
                        if (g == 1) {
                            labels[g_id] = labels[e_id];
                        }
                    }
                    else {
                        if (g == 1) {
                            if (d == 1) {
                                labels[g_id] = labels[d_id];
                            }
                            else {
                                if (f == 1) {
                                    labels[g_id] = labels[f_id];
                                }
                                else {
                                    labels[g_id] = next_label; // Another mistake in the paper (e was changed to g) otherwise a bg pixel would be labled
                                    parent[next_label] = next_label;
                                    next_label++;
                                }
                            }
                        }
                    }
                }
            } // for width
        } // for height

        #pragma omp critical // get the maximal label
        {
            if (next_label > global_max_label) {
                global_max_label = next_label;
            }
        }

        // merge chunk borders
        #pragma omp for
        for (int i = size; i < img->height; i += size) { // for every chunk
            //printf("merging at: %d\n", i);
            for (int j = 0; j < img->width; j++) { // for element in (first-chunk-) row
                if (labels[i * img->width + j] != 0) { // if curr is an object
                    if (labels[(i * img->width + j) - img->width] != 0) { // if over curr is an object
                        merger(parent, labels[i * img->width + j], labels[(i * img->width + j) - img->width]); // merge labels of e and b
                    }
                    else {
                        if (labels[(i * img->width + j) - img->width - 1] != 0) { // if left over curr is an object
                            merger(parent, labels[i * img->width + j], labels[(i * img->width + j) - img->width - 1]); // merge labels of e and a
                        }
                        if (labels[(i * img->width + j) - img->width + 1] != 0) { // if right over curr is an object
                            merger(parent, labels[i * img->width + j], labels[(i * img->width + j) - img->width + 1]); // merge labels of e and c
                        }
                    }
                }
            }
            //i = i + size; // is done in loop-head
        }
        
    }
        flatten(parent, img->size); // oder count

        // correct labels after union
        #pragma omp for // in the paper this is sequential
        for (int i = 0; i < img->size; i++) {
            labels[i] = parent[labels[i]];
        }
    //}

    end = omp_get_wtime();
    printf("Execution time: %f seconds\n", end - start);


    bool found_error = check_img(img, labels);
    printf("Result is %s.\n", found_error ? "incorrect" : "correct");

    if (img->size < 20000 * 20000 + 1) {
        char filename[256];
        sprintf(filename, "colored-%s", img_name);  
        save_labeled_image(filename, labels, img->width, img->height, global_max_label);
    } else {
        printf("Image is too large to save a colored version.");
    }
    

    free_binary_image(img);
    return 0;
}
// compile with: gcc -fopenmp -lm -O3 PARemSP.c -o paremsp

