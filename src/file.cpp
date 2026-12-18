
#include <string.h>
#include <stdio.h>
#include <libraries/asl.h>
#include <intuition/intuition.h>
#include <proto/dos.h>
#include <proto/asl.h>

/* Asks for an icon. Returns the path without ".info" (other names, such
   as name.iced, come back whole); iconname gets the file part as chosen
   and drawer (1024 bytes) the drawer. */
char *RequestFile( struct Window *parentwin, BOOL savemode, char *drawer, char *iconname )
{
        struct FileRequester *req;
        BOOL result=FALSE;
        static char name[1024];
        size_t n;

        if ((req = (struct FileRequester *)IAsl->AllocAslRequest(ASL_FileRequest, NULL)) != NULL)
        {
                /* Open shows all files: icons, icons saved with layers
                   and pictures, which need no name ending (iconed tells
                   them apart by their contents). */
                if (IAsl->AslRequestTags((APTR)req, ASLFR_Window, parentwin, ASLFR_DoSaveMode, savemode,
                        ASLFR_DoPatterns, !savemode,
                        ASLFR_InitialPattern, savemode ? "#?.info" : "#?",
                        ASLFR_InitialDrawer, drawer, TAG_DONE))
                {
                    snprintf(name, sizeof(name), "%s", req->fr_Drawer);
                    snprintf(drawer, 1024, "%s", req->fr_Drawer);
                    snprintf(iconname, 256, "%s", req->fr_File);
                    if (req->fr_File[0] != '\0' && IDOS->AddPart(name, req->fr_File, sizeof(name)))
                    {
                        n = strlen(name);
                        if (n > 5 && strcasecmp(name + n - 5, ".info") == 0)
                            name[n - 5] = '\0';
                        result = TRUE;
                    }
                }
                IAsl->FreeAslRequest((APTR)req);
        }
        else
                printf("Cannot allocate ASL Request.\n");
        if (result)
                return name;
        else
                return NULL;
}

/* Where to save an icon with its layers (.iced); initial is the
   suggested file name. */
char *RequestLayersFile( struct Window *parentwin, char *drawer, const char *initial )
{
        struct FileRequester *req;
        BOOL result=FALSE;
        static char name[1024];

        if ((req = (struct FileRequester *)IAsl->AllocAslRequest(ASL_FileRequest, NULL)) != NULL)
        {
                if (IAsl->AslRequestTags((APTR)req, ASLFR_Window, parentwin, ASLFR_DoSaveMode, TRUE,
                        ASLFR_TitleText, "Save with layers",
                        ASLFR_DoPatterns, TRUE, ASLFR_InitialPattern, "#?.iced",
                        ASLFR_InitialDrawer, drawer, ASLFR_InitialFile, initial, TAG_DONE))
                {
                        strcpy(name, req->fr_Drawer);
                        strcpy(drawer, name);
                        IDOS->AddPart(name, req->fr_File, sizeof(name) - 1);
                        result = req->fr_File[0] != '\0';
                }
                IAsl->FreeAslRequest((APTR)req);
        }
        if (result)
                return name;
        else
                return NULL;
}

/* An icon (.info) to add to the project's shared layers. */
char *RequestInfoFile( struct Window *parentwin, char *drawer )
{
        struct FileRequester *req;
        BOOL result=FALSE;
        static char name[1024];

        if ((req = (struct FileRequester *)IAsl->AllocAslRequest(ASL_FileRequest, NULL)) != NULL)
        {
                if (IAsl->AslRequestTags((APTR)req, ASLFR_Window, parentwin,
                        ASLFR_TitleText, "Add an icon as a shared layer",
                        ASLFR_DoPatterns, TRUE, ASLFR_InitialPattern, "#?.info",
                        ASLFR_InitialDrawer, drawer, TAG_DONE))
                {
                        strcpy(name, req->fr_Drawer);
                        strcpy(drawer, name);
                        IDOS->AddPart(name, req->fr_File, sizeof(name) - 1);
                        result = req->fr_File[0] != '\0';
                }
                IAsl->FreeAslRequest((APTR)req);
        }
        if (result)
                return name;
        else
                return NULL;
}
