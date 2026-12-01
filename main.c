#include<stdio.h>
#include<math.h>
#include "raylib.h"
#include "raymath.h"

// NES Resolution for canvas
#define CANVAS_W 256
#define CANVAS_H 224
#define SCALE 3.5
#define MAX_NODES 18
#define MAX_LEGS 18
#define BASE_FOOT_SPEED 8.0f // this is multiplied with the distance factor of the other leg of the current pair to slow down the current leg or speed it up based on how far behind the other leg is lagging
#define BONE_1_RATIO 0.5f

typedef struct {
    Vector2 targetPos;
    Vector2 currentPos; 
    float legLength;
    float angleOffset;
    int parentNodeNumber;
    bool stepTriggered;
    bool gaitFlag; 
} Leg;

typedef struct {
    int nodesAmount; // NEVER greater than 18
    float linkLength;
    float speed;
    Color color;
    int legsAmount;

    //!TODO: Need to see how to make these arrays below dynamic
    Leg legs[MAX_LEGS];
    Vector2 nodes[MAX_NODES]; 
} Tikku;

//!TODO: Wonder if it's the best way to handle this.
float nodeWidths[18] = {
    5.0f, //1
    3.0f, //2 Arms 
    4.0f, //3
    5.0f, //4
    5.0f, //5
    5.0f, //6
    4.5f, //7 Legs
    4.25f, //8
    4.0f, //9
    3.8f, //10
    3.5f, //11
    3.2f, //12
    3.0f, //13
    2.0f, //14
    1.5f, //15
    1.25f, //16
    1.0f, //17
    0.85f, //18
};

// Function to update rope nodes movement with respect to a target point 
void updateTikkuNodes(Tikku* rope, Vector2 targetPoint){
    for(int i=0; i<rope->nodesAmount; i++){
        if(i==0){
            // HEAD NODE
            // Calculate difference of HEADER and POINTER pos and distance
            Vector2 headNode = rope->nodes[i];

            //!TODO: search by float dY and use the DRY principle to encapsulate code
            float dY = targetPoint.y - headNode.y; // How far head node is vertically from target 
            float dX = targetPoint.x - headNode.x; // How far head node is horizontally from target
            float dist = sqrtf(dY*dY + dX*dX); // Distance between head node and target
            if(dist > nodeWidths[i]){
                rope->nodes[0] = (Vector2) {
                    headNode.x + (dX/dist)*rope->speed, // Normalized x displacement times speed
                    headNode.y + (dY/dist)*rope->speed  // Normalized y displacement times speed
                };
            }
        } else {
            // CHILDREN NODES
            Vector2 currentNode = rope->nodes[i];
            Vector2 previousNode = rope->nodes[i-1];
            
            // Find scalar distance between previous node and current node
            float dY = previousNode.y - currentNode.y;
            float dX = previousNode.x - currentNode.x;
            float dist = sqrtf(dY*dY + dX*dX);
            float dAng = atan2f(dY, dX);

            float offsetInDeg;
            float diffToReachLinkLength = dist - rope->linkLength;
            if(i==1){
              //printf("link length difference %f\n", dist - rope->linkLength);
              offsetInDeg = 20.0f;
            } else {
              offsetInDeg = 0.0f;
            }

            dAng += (offsetInDeg * DEG2RAD);
           
            //!TODO: This diffToReachLinkLength/2.0f factor was added to catch up the nodes so that they don't exceed link length however in its current state it is pretty jittery, need to figure out a way to make it gradual smh?
            if(diffToReachLinkLength > 4){
                rope->nodes[i] = (Vector2) {
                    currentNode.x + cosf(dAng) * (rope->speed + (diffToReachLinkLength/2.0f)),
                    currentNode.y + sinf(dAng) * (rope->speed + (diffToReachLinkLength/2.0f))
                };
            } else if(diffToReachLinkLength > 0){
                rope->nodes[i] = (Vector2) {
                    currentNode.x + cosf(dAng) * (rope->speed),
                    currentNode.y + sinf(dAng) * (rope->speed)
                };
            }
        }
    }
}
// Function to draw all the rope nodes, to be called from raylib loop
void drawTikkuNodes(Tikku* rope){
    for(int n=0; n<rope->nodesAmount; n++){
        Vector2 currentNode = rope->nodes[n];
        DrawPixelV(currentNode, rope->color);
        DrawCircleLinesV(currentNode, nodeWidths[n], rope->color);
        if(n!=0){
            Vector2 previousNode = rope->nodes[n-1];
            DrawLine(currentNode.x, currentNode.y, previousNode.x, previousNode.y, rope->color);
        }
    }
}

void updateLegs(Tikku* rope){
    for(int legNumber=0; legNumber < rope->legsAmount; legNumber++){
        // Current leg in the for loop 
        Leg *currentLeg = &rope->legs[legNumber];

        // The other leg of the current pair
        Leg *theOtherLegOfCurrentPair;
        bool isRightLeg = (legNumber % 2 == 0); // Our program draws first the right leg, then the left leg, so even ones are right leg
        if(isRightLeg){
            // Right leg is first of the legs[] divided into two, therefore add 1 to it to reach the other leg
            theOtherLegOfCurrentPair = &rope->legs[legNumber+1];
        } else {
            // Left leg is always the second of the legs[] divided into two, therefore subtract 1 
            theOtherLegOfCurrentPair = &rope->legs[legNumber-1];
        }

        // Need to find how far the other leg is from its target, to adjust the current leg speed accordingly
        Vector2 otherLegDistVect = Vector2Subtract(theOtherLegOfCurrentPair->targetPos, theOtherLegOfCurrentPair->currentPos);
        float otherLegDist = sqrtf(otherLegDistVect.x*otherLegDistVect.x + otherLegDistVect.y*otherLegDistVect.y);
        float otherLegDistFactor = otherLegDist / theOtherLegOfCurrentPair->legLength;

        // Range of otherLegDistFactor is 0 to 1 depending on how far the other leg is
        // 1 when leg is farthest, 0 when leg is closest
        float footSpeed = rope->speed * otherLegDistFactor * otherLegDistFactor * otherLegDistFactor * otherLegDistFactor * BASE_FOOT_SPEED;

        // If node = 1 that'd just be the head node, can't add legs
        if(currentLeg->parentNodeNumber < 2){
            return;
        } else {
            // Offset by -1 so that the correct node can be referenced (arrays start with 0 not 1)
            int nodeNumber = currentLeg->parentNodeNumber - 1;
            
            //=== SOURCE TARGET NODE AND ANGLE CALCULATIONS ===
            // Source node is main leg node, target is the one ahead of it
            Vector2 sourceNode = rope->nodes[nodeNumber];    
            Vector2 targetNode = rope->nodes[nodeNumber-1];  

            // Find the angles between source and target nodes
            Vector2 sourceToTargetVec = Vector2Subtract(targetNode, sourceNode);
            Vector2 targetToSourceVec = Vector2Subtract(sourceNode, targetNode);
            float sourceToTargetAngle =  atan2(sourceToTargetVec.y, sourceToTargetVec.x);
            float targetToSourceAngle =  sourceToTargetAngle + M_PI;

            //=== FINDING AND ASSIGNING TARGET POS OF CURRENT LEG ===
            // Leg pos vector is calculated by first finding out the vector between the two nodes
            // and then adding the offset angle to them, times leg length. 

            // This is the target pos for implementing walking
            Vector2 legTargetPos = {                
                sourceNode.x + cosf(sourceToTargetAngle + currentLeg->angleOffset) * currentLeg->legLength, 
                sourceNode.y + sinf(sourceToTargetAngle + currentLeg->angleOffset) * currentLeg->legLength
            };
            // targetPos is being set 60 times per second
            currentLeg->targetPos = legTargetPos;

            // When initialized, currentpos is 0, so the first frame of raylib sets the legs currentPos as targetPos, commenting this causes the current pos to go to top left corner (0,0) and then as walking happens it becomes alright
            if(currentLeg->currentPos.x == 0 &&  currentLeg->currentPos.y == 0){
                currentLeg->currentPos = legTargetPos;
            }

            //=== FIND legDist ===
            // Find legDist between currentPos and currentTargetPos
            Vector2 currentLegTargetPos = currentLeg->targetPos;
            Vector2 currentLegCurrentPos = currentLeg->currentPos;
            float legDY = currentLegTargetPos.y - currentLegCurrentPos.y;
            float legDX = currentLegTargetPos.x - currentLegCurrentPos.x;
            float legDist = sqrtf(legDY*legDY + legDX*legDX);

            //=== GAIT AND STEP-TRIGGER LOGIC === 
            // If current step is gait enabled, 
            // && distance has exceeded leg length,
            // && stepTriggered is false, then mark stepTriggered to be true
            if(currentLeg->stepTriggered == false){
                if(legDist >= currentLeg->legLength && currentLeg->gaitFlag == true){
                    currentLeg->stepTriggered=true;
                }

            } 
            // If stepTriggered is true, calculate step and add step displacement to currentPos
            //!TODO: Add more comments here
            else if (currentLeg->stepTriggered == true){
                // pixel per frame distance exceeds how far it has to be, clamped to how far it has to be 
                if(footSpeed > legDist) {
                    footSpeed = legDist;
                }
                float xDisplacement = currentLeg->currentPos.x + (legDX/legDist) * footSpeed;
                float yDisplacement = currentLeg->currentPos.y + (legDY/legDist) * footSpeed;
                currentLeg->currentPos.x = xDisplacement;
                currentLeg->currentPos.y = yDisplacement;

                // Prevent overshooting
                if(legDist <= footSpeed){
                    currentLeg->currentPos = currentLeg->targetPos;
                    currentLeg->stepTriggered = false;
                    currentLeg->gaitFlag = false;
                    theOtherLegOfCurrentPair->gaitFlag = true;
                }
            }

            //=== ELBOW LOGIC ===
            // Calculate elbow points and we'll draw those bones instead of directly drawing from source to current foot pos
            Vector2 elbowPoint;
            //!NOTE: Later I can implement variable leg length
            float bone1Length=currentLeg->legLength * BONE_1_RATIO; // A
            float bone2Length=currentLeg->legLength * (1.0f-BONE_1_RATIO); // B
            float angleBetweenSourceNodeAndCurrentFootPos; // Alpha
            float distBetweenSourceNodeAndCurrentFootPos; // R
            float elbowAngle; // Beta Star of the show, everyonen else essembled for this guy
            // sourceNode and currentLeg->currentPos
            Vector2 currentFootVecMinusSourceNode = Vector2Subtract(currentLeg->currentPos, sourceNode);
            angleBetweenSourceNodeAndCurrentFootPos = atan2(currentFootVecMinusSourceNode.y, currentFootVecMinusSourceNode.x);
            distBetweenSourceNodeAndCurrentFootPos = Vector2Distance (currentLeg->currentPos, sourceNode);

            // I believe it's law of cosines or something idk, I derived it from first principles because Bone 1(A), Bone2 (B), the currentPos from sourceNode vector (R) make a "locked" triangle which can be used to find the elbow angle
            if(isRightLeg){
                elbowAngle = angleBetweenSourceNodeAndCurrentFootPos + acosf(
                    (bone1Length*bone1Length + 
                    distBetweenSourceNodeAndCurrentFootPos*distBetweenSourceNodeAndCurrentFootPos -
                    bone2Length * bone2Length) /
                    (2 * bone1Length * distBetweenSourceNodeAndCurrentFootPos)
                );
            } else {
                elbowAngle = angleBetweenSourceNodeAndCurrentFootPos - acosf(
                    (bone1Length*bone1Length + 
                    distBetweenSourceNodeAndCurrentFootPos*distBetweenSourceNodeAndCurrentFootPos -
                    bone2Length * bone2Length) /
                    (2 * bone1Length * distBetweenSourceNodeAndCurrentFootPos)
                );
            }
            
            if(isRightLeg){
                elbowPoint = (Vector2) {
                    sourceNode.x + cos(elbowAngle) * bone1Length,
                    sourceNode.y + sin(elbowAngle) * bone1Length
                };
            } else {
                elbowPoint = (Vector2) {
                    sourceNode.x + cos(elbowAngle) * bone1Length,
                    sourceNode.y + sin(elbowAngle) * bone1Length
                };
            }

            //=== DRAW LOGIC ===
            DrawLineV(
                sourceNode,
                elbowPoint,
                RED
            );

            DrawLineV(
                elbowPoint,
                currentLeg->currentPos,
                RED
            );

            DrawCircleV(currentLeg->currentPos, 2.7f, RED);
            
            // Target foot pos
            // DrawCircleV(currentLeg->targetPos, 2.7f, BLUE);

            //!LOGGING: Dist step and length
            // DrawText(TextFormat("Dist: %.2f", legDist), 10, 10, 8, WHITE);
            // DrawText(TextFormat("Step?: %i",  currentLeg->stepTriggered), 70, 10, 8, WHITE);
            // DrawText(TextFormat("Len: %.2f",  currentLeg->legLength), 120, 10, 8, WHITE);

            //!LOGGING: Misc
            // printf("currentLeg->angleOffset: %f\n", currentLeg->angleOffset);
            // printf("currentLeg->legLength: %f\n", currentLeg->legLength);
            // printf("dAngle + currentLeg->angleOffset %f\n", dAngle + currentLeg->angleOffset);
            // printf("cosf(dAngle + currentLeg->angleOffset): %f\n", cosf(dAngle + currentLeg->angleOffset));

            //!LOGGING: 
            // printf("atan2 : %f\n", atan2f(dY, dX));
            // printf("final angle: %f\n", angle);
            // printf("source : %f , %f \n ", sourceNode.x, sourceNode.y);
            // printf("target : %f , %f \n", sourceNode.x + cosf(dAngle + currentLeg->angleOffset) * currentLeg->legLength, sourceNode.y + sinf(dAngle + currentLeg->angleOffset) * currentLeg->legLength);
  
        }
    }
}

// Function to init/make rope 
Tikku initTikku(int nodesAmount, float linkLength, float speed, Color color, int legsAmount, Vector2 startPos){
    Tikku r = {
        .nodesAmount = nodesAmount,
        .linkLength = linkLength,
        .speed = speed,
        .color = color,
        .legsAmount = legsAmount
    };

    for(int i=0; i<nodesAmount; i++){
        r.nodes[i] = startPos;
    }

    return r;
}

void initLegs(Tikku* r, float legLength, float angleOffset, int legNodes[]){
    for(int i=0; i < r->legsAmount; i++){
        Leg l = {
            .targetPos={0},
            .currentPos={0},
            .legLength=legLength,
            .stepTriggered=false
        };

        // Right leg, add angle
        if(i%2 == 0){
            l.angleOffset = +angleOffset * DEG2RAD;
        } 
        // Left leg, subtract angle
        else {
            l.angleOffset = -angleOffset * DEG2RAD;
        }
        l.gaitFlag = ((i/2) + (i%2)) % 2;
        l.parentNodeNumber = legNodes[i/2];
        r->legs[i] = l;
    }
}

// Colors
Color lightPink      = (Color){ 255, 228, 235, 255 }; // really light pink
Color lightSageGreen = (Color){ 214, 232, 208, 255 }; // really light sage green
Color darkPink       = (Color){ 199,  36,  94, 255 }; // deep rose pink
Color darkGreen      = (Color){  34,  84,  45, 255 }; // deep forest green


int main() {
    // Init window and set FPS to upscaled res (4x the Canvas)
    SetConfigFlags(FLAG_WINDOW_RESIZABLE);
    InitWindow(CANVAS_W * SCALE, CANVAS_H * SCALE, "Peach 🍑");
    SetTargetFPS(60);

    //Create render texture, basically our little canvas
    RenderTexture2D canvasRenderTexture = LoadRenderTexture(CANVAS_W, CANVAS_H);
    //Nearest Neighbor filter for our canvas, maybe to handle upscaling !DOUBT
    SetTextureFilter(canvasRenderTexture.texture, TEXTURE_FILTER_POINT);

    // Tikku instantiate
    Tikku tikku1 = initTikku(18, 9.0f, 1.75f, lightPink, 4, (Vector2){100, 100});
    initLegs(&tikku1, 16.0f, 30.0f, (int[]){2, 7});
    //Tikku tikku2 = initTikku(18, 9.0f, 0.25f, lightSageGreen, 4, (Vector2){50, 50});
    //initLegs(&tikku2, 22.0f, 18.0f, (int[]){2, 7});

    // Centering head node code commented for now
    // Set node[0] to be head position in the center
    // tikku1.nodes[0] = (Vector2){CANVAS_W/2, CANVAS_H/2};

    //RAYLIB LOOP
    while(!WindowShouldClose()){
        // Draw at small canvas resolution first
        BeginTextureMode(canvasRenderTexture);
            ClearBackground(BLACK);
            
            // Get correct position of mouse as canvas is SCALED down
            Vector2 pointerPos = {
                GetMousePosition().x / SCALE - 5,
                GetMousePosition().y / SCALE - 5
            };

            // Update nodes of rope 60 times per second
            updateTikkuNodes(&tikku1, pointerPos);
            //updateTikkuNodes(&tikku2, pointerPos);
            // Draw updated nodes 60 times per second 
            drawTikkuNodes(&tikku1);
            // drawTikkuNodes(&tikku2);
            //!TODO: Think whether there's any benefit at all to separating updateLegs() from drawLegs()
            updateLegs(&tikku1);
            // updateLegs(&tikku2);

            // Draw Mouse Pointer
            DrawPixel(pointerPos.x, pointerPos.y, RED);

            //!LOGGING: can leave these commented for now
            // printf("dist = %f \n", dist);
            // printf("dy: %f, dx: %f\n", dY, dX);
            // printf("headPos.x: %f, headPos.y: %f\n", headPos.x, headPos.y);

        EndTextureMode();

        // Draw Upscaled Canvas
        BeginDrawing();
            // ClearBackground(WHITE);
            Rectangle src = {0, 0, CANVAS_W, -CANVAS_H};
            Rectangle dest = {0, 0, CANVAS_W * SCALE, CANVAS_H * SCALE};
            DrawTexturePro(canvasRenderTexture.texture, src, dest, (Vector2){0, 0}, 0.0f, WHITE);

        EndDrawing();
    }


    UnloadRenderTexture(canvasRenderTexture);
    printf("cos %f \n", cosf(0.0f)) ;
    CloseWindow();
    
    return 0;
}
