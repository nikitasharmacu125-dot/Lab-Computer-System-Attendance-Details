#include <stdio.h>
#include <string.h>
#include <time.h>
#include <stdlib.h>    // added: declares atoi, atoll, malloc/free, etc.

struct LabRecord {
    int systemNo;
    char studentName[50];
    char startTime[20];
    char endTime[20];
    int duration; // in minutes
    time_t startEpoch; // persisted
    time_t endEpoch;   // persisted; 0 if not set yet
};

// append-one-record to disk (simple append, flush on close)
static int persist_append(const struct LabRecord *r) {
    FILE *f = fopen("lab_records.txt", "a");
    if (!f) return 0;
    // format: systemNo|startEpoch|endEpoch|duration|name\n
    // use '|' as delimiter to allow commas in name
    fprintf(f, "%d|%lld|%lld|%d|%s\n",
            r->systemNo,
            (long long)r->startEpoch,
            (long long)r->endEpoch,
            r->duration,
            r->studentName);
    fclose(f);
    return 1;
}

// load persisted records into array; returns number loaded
static int persist_load(struct LabRecord *records, int max) {
    FILE *f = fopen("lab_records.txt", "r");
    if (!f) return 0;
    char line[512];
    int idx = 0;
    while (idx < max && fgets(line, sizeof(line), f)) {
        // strip newline
        line[strcspn(line, "\r\n")] = '\0';
        // parse tokens
        char *p = line;
        char *tok;
        // systemNo
        tok = strtok(p, "|");
        if (!tok) continue;
        records[idx].systemNo = atoi(tok);
        // startEpoch
        tok = strtok(NULL, "|");
        if (!tok) continue;
        records[idx].startEpoch = (time_t)atoll(tok);
        // endEpoch
        tok = strtok(NULL, "|");
        if (!tok) continue;
        records[idx].endEpoch = (time_t)atoll(tok);
        // duration
        tok = strtok(NULL, "|");
        if (!tok) continue;
        records[idx].duration = atoi(tok);
        // name (rest)
        tok = strtok(NULL, "");
        if (tok) {
            strncpy(records[idx].studentName, tok, sizeof(records[idx].studentName) - 1);
            records[idx].studentName[sizeof(records[idx].studentName) - 1] = '\0';
        } else {
            records[idx].studentName[0] = '\0';
        }

        // fill human-readable times
        if (records[idx].startEpoch) {
            struct tm *t = localtime(&records[idx].startEpoch);
            strftime(records[idx].startTime, sizeof(records[idx].startTime), "%Y-%m-%d %H:%M", t);
        } else records[idx].startTime[0] = '\0';

        if (records[idx].endEpoch) {
            struct tm *t = localtime(&records[idx].endEpoch);
            strftime(records[idx].endTime, sizeof(records[idx].endTime), "%Y-%m-%d %H:%M", t);
        } else records[idx].endTime[0] = '\0';

        // if endEpoch==0 -> incomplete (maybe due to crash). close it now using current time:
        if (records[idx].endEpoch == 0) {
            time_t now = time(NULL);
            records[idx].endEpoch = now;
            // compute duration in minutes
            long diff = (long)difftime(records[idx].endEpoch, records[idx].startEpoch);
            if (diff < 0) diff += 24*60*60; // fallback
            records[idx].duration = (int)(diff / 60);
            struct tm *t = localtime(&records[idx].endEpoch);
            strftime(records[idx].endTime, sizeof(records[idx].endTime), "%Y-%m-%d %H:%M", t);
            // Note: we don't rewrite the file here; you can implement compaction/repair if desired.
        }

        idx++;
    }
    fclose(f);
    return idx;
}

int main() {
    struct LabRecord records[50];
    int n = 0, choice, i, searchSystem;

    // load persisted records at startup
    n = persist_load(records, (int)(sizeof(records)/sizeof(records[0])));
    if (n > 0) printf("Loaded %d persisted records.\n", n);

    do {
        printf("\nLab Tracker Menu:\n1. Add Record\n2. View Records\n3. Search by System\n4. Exit\n");
        printf("Enter your choice: ");
        if (scanf("%d", &choice) != 1) { while(getchar()!='\n'); continue; }

        switch(choice) {
            case 1:
                if (n >= (int)(sizeof(records)/sizeof(records[0]))) {
                    printf("Record limit reached.\n");
                    break;
                }
                printf("Enter system number: ");
                if (scanf("%d", &records[n].systemNo) != 1) { while(getchar()!='\n'); break; }
                printf("Enter student name: ");
                scanf(" %49[^\n]", records[n].studentName);
                printf("Enter start time (HH:MM) or press Enter for now: ");
                // consume leftover newline then try fgets
                while (getchar() != '\n') {}
                char temp[32];
                if (!fgets(temp, sizeof(temp), stdin)) temp[0] = '\0';
                temp[strcspn(temp, "\r\n")] = '\0';

                time_t now = time(NULL);
                struct tm tnow = *localtime(&now);
                int sh= -1, sm= -1;
                if (temp[0] == '\0') {
                    // use current time
                    records[n].startEpoch = now;
                } else {
                    if (sscanf(temp, "%d:%d", &sh, &sm) == 2) {
                        struct tm st = tnow;
                        st.tm_hour = sh % 24; st.tm_min = sm % 60; st.tm_sec = 0;
                        records[n].startEpoch = mktime(&st);
                    } else records[n].startEpoch = now;
                }

                printf("Enter end time (HH:MM) or press Enter for now: ");
                if (!fgets(temp, sizeof(temp), stdin)) temp[0] = '\0';
                temp[strcspn(temp, "\r\n")] = '\0';
                if (temp[0] == '\0') {
                    records[n].endEpoch = now;
                } else {
                    if (sscanf(temp, "%d:%d", &sh, &sm) == 2) {
                        struct tm et = tnow;
                        et.tm_hour = sh % 24; et.tm_min = sm % 60; et.tm_sec = 0;
                        records[n].endEpoch = mktime(&et);
                        if (records[n].endEpoch < records[n].startEpoch) records[n].endEpoch += 24*60*60;
                    } else records[n].endEpoch = records[n].startEpoch;
                }

                // compute duration
                {
                    long diff = (long)difftime(records[n].endEpoch, records[n].startEpoch);
                    if (diff < 0) diff += 24*60*60;
                    records[n].duration = (int)(diff / 60);
                }

                // fill human-readable fields
                {
                    struct tm *t = localtime(&records[n].startEpoch);
                    strftime(records[n].startTime, sizeof(records[n].startTime), "%Y-%m-%d %H:%M", t);
                    t = localtime(&records[n].endEpoch);
                    strftime(records[n].endTime, sizeof(records[n].endTime), "%Y-%m-%d %H:%M", t);
                }

                // persist immediately so crash won't lose this record
                if (!persist_append(&records[n])) {
                    printf("Warning: failed to persist record to disk.\n");
                }
                printf("Recorded duration: %d minutes\n", records[n].duration);
                n++;
                break;
            case 2:
                printf("\nAll Lab Records:\n");
                for (i = 0; i < n; i++) {
                    printf("System: %d, Student: %s, Start: %s, End: %s, Duration: %d min\n",
                      records[i].systemNo, records[i].studentName, records[i].startTime, records[i].endTime, records[i].duration);
                }
                break;
            case 3:
                printf("Enter system number to search: ");
                if (scanf("%d", &searchSystem) != 1) { while(getchar()!='\n'); break; }
                for (i = 0; i < n; i++) {
                    if (records[i].systemNo == searchSystem)
                        printf("System: %d, Student: %s, Duration: %d min\n",
                            records[i].systemNo, records[i].studentName, records[i].duration);
                }
                break;
        }
    } while(choice != 4);

    return 0;
}
